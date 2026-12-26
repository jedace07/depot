// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <QObject>
#include <QPointer>

class QProcess;
class QSocketNotifier;

/// Runs a command on a pseudo-terminal and answers the flatpak CLI's questions the way -y would.
/// flatpak only asks its questions on a terminal, and flatpak-spawn passes the terminal on to the host
class PromptTerminal : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~PromptTerminal() override;

    /// Starts the prepared `process` on the terminal, returning an error message or an empty string
    QString start(QProcess &process);
    /// Reads what is left of the output and closes the terminal, once the command is over
    void finish();

    /// The errors in what a command printed on a terminal, where output and errors are mixed together
    static QString errorsIn(const QString &output);

Q_SIGNALS:
    void output(const QByteArray &bytes);

private:
    void read();
    void answer(const QByteArray &bytes);
    void close();

    int m_fd = -1;
    QPointer<QSocketNotifier> m_notifier;
    /// The end of the output so far, where a question shows up
    QByteArray m_tail;
};
