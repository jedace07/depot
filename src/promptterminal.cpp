// SPDX-License-Identifier: MPL-2.0

#include "promptterminal.h"

#include <KLocalizedString>

#include <QProcess>
#include <QRegularExpression>
#include <QSocketNotifier>

#include <cerrno>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace
{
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
}

PromptTerminal::~PromptTerminal()
{
    close();
}

QString PromptTerminal::start(QProcess &process)
{
    int child = -1;
    m_fd = openTerminal(child);
    if (m_fd < 0) {
        return i18nc("@info", "Could not open a terminal to run flatpak on: %1", qt_error_string(errno));
    }
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PromptTerminal::read);

    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setChildProcessModifier([child] {
        ::dup2(child, STDIN_FILENO);
        ::dup2(child, STDOUT_FILENO);
        ::dup2(child, STDERR_FILENO);
    });
    process.start();
    // Only the command keeps it open, so reading stops once the command is over
    ::close(child);
    return {};
}

void PromptTerminal::finish()
{
    read();
    close();
}

void PromptTerminal::read()
{
    char buffer[4096];
    while (m_fd >= 0) {
        const ssize_t count = ::read(m_fd, buffer, sizeof(buffer));
        if (count > 0) {
            const QByteArray bytes(buffer, count);
            Q_EMIT output(bytes);
            answer(bytes);
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            // EIO once the command is over and nothing is left to read
            if (count == 0 || errno != EAGAIN) {
                m_notifier->setEnabled(false);
            }
            return;
        }
    }
}

void PromptTerminal::answer(const QByteArray &bytes)
{
    // flatpak waits at a question without ending the line, so a question is what the output ends with.
    // Every question is answered the way -y would: yes, or the first choice
    static const QRegularExpression yesNo(QStringLiteral(R"(\[[Yy]/n\]: $)"));
    static const QRegularExpression choice(QStringLiteral(R"(\[\d+-\d+\]: $)"));

    m_tail = QByteArray(m_tail + bytes).right(256);
    const QString tail = QString::fromUtf8(m_tail);
    QByteArray reply;
    if (yesNo.match(tail).hasMatch()) {
        reply = "y\n";
    } else if (choice.match(tail).hasMatch()) {
        reply = "1\n";
    } else {
        return;
    }
    m_tail.clear();
    if (::write(m_fd, reply.constData(), size_t(reply.size())) < 0) {
        qWarning("Could not answer flatpak: %s", qPrintable(qt_error_string(errno)));
    }
}

void PromptTerminal::close()
{
    delete m_notifier;
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

QString PromptTerminal::errorsIn(const QString &output)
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
