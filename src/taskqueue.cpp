// SPDX-License-Identifier: MPL-2.0

#include "taskqueue.h"

#include <KLocalizedString>

#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>
#include <QtConcurrentRun>

#include <cerrno>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace
{
constexpr qsizetype MaxErrorOutput = 32 * 1024;

/// Opens a pseudo-terminal, returning the end Depot reads and writes and setting `child` to the end
/// the command gets, or returning -1 on failure
int openTerminal(int &child)
{
    const int terminal = ::posix_openpt(O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (terminal < 0) {
        return -1;
    }
    char name[128];
    if (::grantpt(terminal) != 0 || ::unlockpt(terminal) != 0 || ::ptsname_r(terminal, name, sizeof(name)) != 0) {
        ::close(terminal);
        return -1;
    }
    child = ::open(name, O_RDWR | O_NOCTTY | O_CLOEXEC);
    if (child < 0) {
        ::close(terminal);
        return -1;
    }

    // Answers are not echoed back into the output, apart from ending the line they answer
    termios attributes;
    if (::tcgetattr(child, &attributes) == 0) {
        attributes.c_lflag &= ~ECHO;
        attributes.c_lflag |= ECHONL;
        ::tcsetattr(child, TCSANOW, &attributes);
    }
    // flatpak lays out its tables for the terminal's width
    winsize size{};
    size.ws_row = 50;
    size.ws_col = 200;
    ::ioctl(terminal, TIOCSWINSZ, &size);
    ::fcntl(terminal, F_SETFL, ::fcntl(terminal, F_GETFL) | O_NONBLOCK);
    return terminal;
}

/// The errors in what a command printed on a terminal, where its output and errors are mixed together
QString terminalErrors(const QString &output)
{
    static const QRegularExpression lineBreaks(QStringLiteral("[\r\n]+"));
    QStringList errors;
    QString last;
    for (const QString &line : output.split(lineBreaks, Qt::SkipEmptyParts)) {
        const QString text = line.trimmed();
        if (text.isEmpty()) {
            continue;
        }
        last = text;
        if (text.startsWith(QLatin1String("error:"), Qt::CaseInsensitive)) {
            errors << text;
        }
    }
    // flatpak prints its errors last, which helps when they are translated
    return errors.isEmpty() ? last : errors.join(QLatin1Char('\n'));
}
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

    int terminalChild = -1;
    if (step.answerPrompts) {
        m_terminal = openTerminal(terminalChild);
        if (m_terminal < 0) {
            stepDone(i18nc("@info", "Could not open a terminal to run flatpak on: %1", qt_error_string(errno)));
            return;
        }
        m_terminalTail.clear();
    }

    auto *process = new QProcess(this);
    m_process = process;
    Host::Environment env = step.env;
    if (step.answerPrompts) {
        // Keeps the output plain, as it is without a terminal, so progress reads the same
        env.insert(QStringLiteral("FLATPAK_FANCY_OUTPUT"), QStringLiteral("0"));
    }
    Host::prepare(*process, step.command, env, step.onHost);

    if (step.answerPrompts) {
        // flatpak only asks its questions on a terminal. flatpak-spawn passes the terminal on to the host
        process->setStandardInputFile(QProcess::nullDevice());
        process->setStandardOutputFile(QProcess::nullDevice());
        process->setStandardErrorFile(QProcess::nullDevice());
        process->setChildProcessModifier([terminalChild] {
            ::dup2(terminalChild, STDIN_FILENO);
            ::dup2(terminalChild, STDOUT_FILENO);
            ::dup2(terminalChild, STDERR_FILENO);
        });
        m_terminalNotifier = new QSocketNotifier(m_terminal, QSocketNotifier::Read, process);
        connect(m_terminalNotifier, &QSocketNotifier::activated, this, &TaskQueue::readTerminal);
    }

    connect(process, &QProcess::readyReadStandardOutput, this, [this, process] {
        handleOutput(process->readAllStandardOutput());
    });
    connect(process, &QProcess::readyReadStandardError, this, [this, process] {
        const QByteArray bytes = process->readAllStandardError();
        if (m_errorOutput.size() < MaxErrorOutput) {
            m_errorOutput += QString::fromUtf8(bytes);
        }
        handleOutput(bytes);
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        process->deleteLater();
        const bool onTerminal = m_terminal >= 0;
        readTerminal();
        closeTerminal();
        if (status == QProcess::NormalExit && exitCode == 0) {
            stepDone({});
            return;
        }
        Host::Result result;
        result.exitCode = exitCode;
        result.crashed = status == QProcess::CrashExit;
        result.err = onTerminal ? terminalErrors(m_errorOutput) : m_errorOutput;
        stepDone(result.errorText());
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            closeTerminal();
            stepDone(process->errorString());
        }
    });

    if (step.progress == TaskStep::Progress::Path) {
        m_pollTimer.start();
    }
    process->start();
    if (terminalChild >= 0) {
        // Only the command keeps it open, so reading stops once the command is over
        ::close(terminalChild);
    }
}

void TaskQueue::readTerminal()
{
    if (m_terminal < 0) {
        return;
    }
    char buffer[4096];
    while (true) {
        const ssize_t count = ::read(m_terminal, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            // EIO once the command is over and nothing is left to read
            if (count == 0 || errno != EAGAIN) {
                if (m_terminalNotifier) {
                    m_terminalNotifier->setEnabled(false);
                }
            }
            return;
        }

        const QByteArray bytes(buffer, count);
        // Errors come through the terminal too
        if (m_errorOutput.size() < MaxErrorOutput) {
            m_errorOutput += QString::fromUtf8(bytes);
        }
        handleOutput(bytes);

        // flatpak waits at a question without ending the line, so a question is what the output ends with.
        // Every question is answered the way -y would: yes, or the first choice
        m_terminalTail = QByteArray(m_terminalTail + bytes).right(256);
        static const QRegularExpression yesNo(QStringLiteral(R"(\[[Yy]/n\]: $)"));
        static const QRegularExpression choice(QStringLiteral(R"(\[\d+-\d+\]: $)"));
        const QString tail = QString::fromUtf8(m_terminalTail);
        QByteArray answer;
        if (yesNo.match(tail).hasMatch()) {
            answer = "y\n";
        } else if (choice.match(tail).hasMatch()) {
            answer = "1\n";
        }
        if (!answer.isEmpty()) {
            m_terminalTail.clear();
            if (::write(m_terminal, answer.constData(), size_t(answer.size())) < 0) {
                qWarning("Could not answer flatpak: %s", qPrintable(qt_error_string(errno)));
            }
        }
    }
}

void TaskQueue::closeTerminal()
{
    delete m_terminalNotifier;
    if (m_terminal >= 0) {
        ::close(m_terminal);
        m_terminal = -1;
    }
    m_terminalTail.clear();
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
