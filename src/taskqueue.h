// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "host.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQueue>
#include <QTimer>

#include <functional>

class QProcess;
class QSocketNotifier;

/// One unit of work in a task: either a command, or a function run on a worker thread
struct TaskStep {
    enum class Progress {
        None,
        /// Parse percentages out of flatpak CLI output
        Flatpak,
        /// Compare the size of `progressPath` against `expectedSize`
        Path,
    };

    QString label;
    QStringList command;
    bool onHost = true;
    Host::Environment env;
    Progress progress = Progress::None;
    /// Runs the command on a terminal and answers yes to the flatpak CLI's questions, as -y does.
    /// Unlike -y, this lets flatpak ask polkit for a password when a change needs one
    bool answerPrompts = false;
    QString progressPath;
    qint64 expectedSize = 0;
    /// Runs instead of a command when set, returning an error message or an empty string
    std::function<QString()> work;
};

struct Task {
    QString title;
    QString doneMessage;
    QList<TaskStep> steps;
    /// Cleans up after a failed or cancelled task, on a worker thread
    std::function<void()> cleanup;
    /// Runs on the main thread once the task is over
    std::function<void(bool success)> finished;
    bool reloadAfter = true;
};

/// Runs long operations one at a time, reporting their progress
class TaskQueue : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    Q_PROPERTY(QString detail READ detail NOTIFY progressChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(int queued READ queued NOTIFY stateChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY stateChanged)

public:
    static TaskQueue *instance();
    static TaskQueue *create(QQmlEngine *, QJSEngine *);

    void enqueue(Task task);

    bool busy() const
    {
        return m_running;
    }
    QString title() const
    {
        return m_current.title;
    }
    QString detail() const
    {
        return m_detail;
    }
    /// From 0 to 1, or negative while the progress is unknown
    double progress() const
    {
        return m_progress;
    }
    int queued() const
    {
        return int(m_queue.size());
    }
    bool cancelling() const
    {
        return m_cancelled;
    }

    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void stateChanged();
    void progressChanged();
    /// A task is over; `message` is the done message on success or the error otherwise
    void taskFinished(const QString &title, bool success, bool cancelled, const QString &message);
    /// A task that changes installed packages or remotes is over
    void reloadNeeded();

private:
    explicit TaskQueue(QObject *parent = nullptr);

    void startNext();
    void runStep();
    void stepDone(const QString &error);
    void finish(bool success, const QString &error);
    void handleOutput(const QByteArray &bytes);
    void readTerminal();
    void closeTerminal();
    void setStepProgress(double fraction, const QString &detail = {});
    void pollPath();

    QQueue<Task> m_queue;
    Task m_current;
    bool m_running = false;
    bool m_cancelled = false;
    qsizetype m_step = 0;
    QPointer<QProcess> m_process;
    QString m_errorOutput;
    QByteArray m_lineBuffer;
    /// The pseudo-terminal a step that answers prompts runs on, and the end of its output so far
    int m_terminal = -1;
    QPointer<QSocketNotifier> m_terminalNotifier;
    QByteArray m_terminalTail;
    QString m_detail;
    double m_progress = -1;
    QTimer m_pollTimer;
    bool m_polling = false;
};
