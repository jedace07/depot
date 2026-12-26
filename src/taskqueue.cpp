// SPDX-License-Identifier: MPL-2.0

#include "taskqueue.h"

#include "host.h"
#include "promptterminal.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QtConcurrentRun>

namespace
{
constexpr qsizetype MaxErrorOutput = 32 * 1024;
}

TaskQueue::TaskQueue(QObject *parent)
    : QObject(parent)
{
    m_pollTimer.setInterval(400);
    connect(&m_pollTimer, &QTimer::timeout, this, &TaskQueue::pollPath);
}

TaskQueue *TaskQueue::instance()
{
    static TaskQueue *queue = new TaskQueue(qApp);
    return queue;
}

TaskQueue *TaskQueue::create(QQmlEngine *, QJSEngine *)
{
    auto *queue = instance();
    QJSEngine::setObjectOwnership(queue, QJSEngine::CppOwnership);
    return queue;
}

void TaskQueue::enqueue(Task task)
{
    m_queue.enqueue(std::move(task));
    Q_EMIT stateChanged();
    startNext();
}

void TaskQueue::cancel()
{
    if (!m_running || m_cancelled) {
        return;
    }
    m_cancelled = true;
    Q_EMIT stateChanged();

    if (m_process && m_process->state() != QProcess::NotRunning) {
        // flatpak-spawn forwards the signal to the host process
        m_process->terminate();
        QTimer::singleShot(5000, m_process, [process = m_process] {
            if (process && process->state() != QProcess::NotRunning) {
                process->kill();
            }
        });
    }
}

void TaskQueue::startNext()
{
    if (m_running || m_queue.isEmpty()) {
        return;
    }
    m_current = m_queue.dequeue();
    m_running = true;
    m_cancelled = false;
    m_step = -1;
    m_progress = -1;
    m_detail.clear();
    Q_EMIT stateChanged();
    Q_EMIT progressChanged();
    stepDone({});
}

void TaskQueue::stepDone(const QString &error)
{
    m_pollTimer.stop();
    if (m_cancelled) {
        finish(false, {});
        return;
    }
    if (!error.isEmpty()) {
        finish(false, error);
        return;
    }
    ++m_step;
    if (m_step >= m_current.steps.size()) {
        finish(true, {});
        return;
    }
    runStep();
}

void TaskQueue::runStep()
{
    const TaskStep &step = m_current.steps.at(m_step);
    setStepProgress(step.progress == TaskStep::Progress::None ? -1 : 0, step.label);

    if (step.work) {
        QtConcurrent::run(step.work).then(this, [this](const QString &error) {
            stepDone(error);
        });
        return;
    }

    m_errorOutput.clear();
    m_lineBuffer.clear();

    auto *process = new QProcess(this);
    m_process = process;
    // On a terminal the output is kept plain, as it is without one, so progress reads the same
    const Host::Environment env = step.answerPrompts ? Host::Environment{{QStringLiteral("FLATPAK_FANCY_OUTPUT"), QStringLiteral("0")}} : Host::Environment{};
    Host::prepare(*process, step.command, env, step.onHost);

    // Errors come through the terminal along with everything else
    PromptTerminal *terminal = step.answerPrompts ? new PromptTerminal(process) : nullptr;
    if (terminal) {
        connect(terminal, &PromptTerminal::output, this, &TaskQueue::handleErrorOutput);
    }
    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        handleOutput(process->readAllStandardOutput());
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        handleErrorOutput(process->readAllStandardError());
    });
    connect(process, &QProcess::finished, this, [this, process, terminal](int exitCode, QProcess::ExitStatus status) {
        process->deleteLater();
        if (terminal) {
            terminal->finish();
        }
        const Host::Result result{
            .exitCode = exitCode,
            .crashed = status == QProcess::CrashExit,
            .err = terminal ? PromptTerminal::errorsIn(m_errorOutput) : m_errorOutput,
        };
        stepDone(result.ok() ? QString() : result.errorText());
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            stepDone(process->errorString());
        }
    });

    if (step.progress == TaskStep::Progress::Path) {
        m_pollTimer.start();
    }
    if (!terminal) {
        process->start();
    } else if (const QString error = terminal->start(*process); !error.isEmpty()) {
        process->deleteLater();
        stepDone(error);
    }
}

void TaskQueue::handleErrorOutput(const QByteArray &bytes)
{
    if (m_errorOutput.size() < MaxErrorOutput) {
        m_errorOutput += QString::fromUtf8(bytes);
    }
    handleOutput(bytes);
}

void TaskQueue::handleOutput(const QByteArray &bytes)
{
    const TaskStep &step = m_current.steps.at(m_step);
    if (step.progress != TaskStep::Progress::Flatpak) {
        return;
    }

    // The CLI redraws its progress line with carriage returns
    m_lineBuffer += bytes;
    static const QRegularExpression separators(QStringLiteral("[\r\n]"));
    QStringList lines = QString::fromUtf8(m_lineBuffer).split(separators);
    m_lineBuffer = lines.takeLast().toUtf8();
    if (!m_lineBuffer.isEmpty()) {
        lines << QString::fromUtf8(m_lineBuffer);
    }

    static const QRegularExpression percentPattern(QStringLiteral(R"((\d{1,3})%)"));
    static const QRegularExpression countPattern(QStringLiteral(R"((\d+)/(\d+))"));
    for (const QString &line : std::as_const(lines)) {
        const auto percent = percentPattern.match(line);
        if (!percent.hasMatch()) {
            continue;
        }
        double fraction = std::clamp(percent.captured(1).toInt(), 0, 100) / 100.0;
        QString detail = step.label;
        const auto count = countPattern.match(line);
        if (count.hasMatch()) {
            const int done = count.captured(1).toInt();
            const int total = count.captured(2).toInt();
            if (total > 0 && done > 0 && done <= total) {
                fraction = (done - 1 + fraction) / total;
                detail = i18nc("@info:status step label, then which item of how many", "%1 (%2 of %3)", step.label, done, total);
            }
        }
        setStepProgress(fraction, detail);
    }
}

void TaskQueue::pollPath()
{
    if (m_polling || m_step < 0 || m_step >= m_current.steps.size()) {
        return;
    }
    const TaskStep &step = m_current.steps.at(m_step);
    if (step.expectedSize <= 0) {
        return;
    }
    m_polling = true;
    const qsizetype stepIndex = m_step;
    QtConcurrent::run(&Host::diskUsage, step.progressPath).then(this, [this, stepIndex](qint64 size) {
        m_polling = false;
        if (!m_running || stepIndex != m_step) {
            return;
        }
        const TaskStep &step = m_current.steps.at(m_step);
        setStepProgress(std::min(0.99, double(size) / double(step.expectedSize)), step.label);
    });
}

void TaskQueue::setStepProgress(double fraction, const QString &detail)
{
    const auto steps = std::max<qsizetype>(1, m_current.steps.size());
    m_progress = fraction < 0 ? -1 : (double(m_step) + fraction) / double(steps);
    if (!detail.isEmpty()) {
        m_detail = detail;
    }
    Q_EMIT progressChanged();
}

void TaskQueue::finish(bool success, const QString &error)
{
    m_pollTimer.stop();
    // Copied rather than moved, so the title stays visible while cleanup runs
    const Task task = m_current;
    const bool cancelled = m_cancelled;

    auto done = [this, task, success, cancelled, error] {
        if (task.finished) {
            task.finished(success);
        }
        m_running = false;
        m_cancelled = false;
        m_current = Task();
        m_progress = -1;
        m_detail.clear();
        Q_EMIT stateChanged();
        Q_EMIT progressChanged();
        Q_EMIT taskFinished(task.title, success, cancelled, success ? task.doneMessage : error);
        if (task.reloadAfter) {
            Q_EMIT reloadNeeded();
        }
        startNext();
    };

    if (!success && task.cleanup) {
        QtConcurrent::run(task.cleanup).then(this, done);
    } else {
        done();
    }
}
