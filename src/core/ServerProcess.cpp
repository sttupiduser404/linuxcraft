#include "ServerProcess.h"
#include "Properties.h"
#include <QRegularExpression>
#include <QTcpServer>
#include <algorithm>
#include <signal.h>
#include <sys/prctl.h>

ServerProcess::ServerProcess(QObject *parent) : QObject(parent)
{
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    // Если программа упадёт, Java получит SIGTERM и успеет сохранить мир.
    m_proc.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
    m_stopTimer.setSingleShot(true);
    m_stopTimer.setInterval(60000);
    connect(&m_stopTimer, &QTimer::timeout, this, &ServerProcess::stopTakesLong);
    connect(&m_proc, &QProcess::readyRead, this, &ServerProcess::read);
    connect(&m_proc, &QProcess::finished, this, &ServerProcess::onExit);
    connect(&m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            setState(State::Stopped);
            emit failed(tr("Не удалось запустить Java: %1").arg(m_proc.errorString()));
        }
    });
}

ServerProcess::~ServerProcess()
{
    m_proc.disconnect(this);
    if (m_proc.state() != QProcess::NotRunning) {
        m_proc.write("stop\n");
        if (!m_proc.waitForFinished(30000)) {
            m_proc.kill();
            m_proc.waitForFinished(3000);
        }
    }
}

void ServerProcess::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    if (s == State::Running)
        m_beacon.start(Properties::load(m_server.propertiesPath()).value("motd", m_server.name), m_port);
    else
        m_beacon.stop();
    emit stateChanged(s);
}

void ServerProcess::start(const ServerInfo &server)
{
    if (m_state != State::Stopped)
        return;
    m_server = server;
    m_stopRequested = false;
    m_hint.clear();
    m_buffer.clear();
    m_decoder.resetState();

    m_port = Properties::load(server.propertiesPath()).value("server-port", "25565").toInt();
    QTcpServer probe;
    if (!probe.listen(QHostAddress::Any, quint16(m_port))) {
        emit failed(tr("Порт %1 уже занят. Останови другой сервер или поменяй порт в настройках").arg(m_port));
        return;
    }
    probe.close();

    setState(State::Preparing);
    m_java.ensure(server.javaMajor, {}, [this](const QString &java, const QString &error) {
        if (m_stopRequested)
            return setState(State::Stopped);
        if (!error.isEmpty()) {
            setState(State::Stopped);
            emit failed(error);
            return;
        }
        launch(java);
    });
}

void ServerProcess::launch(const QString &java)
{
    setState(State::Starting);
    m_proc.setWorkingDirectory(m_server.dir);
    m_proc.start(java, QStringList{
        QString("-Xms%1M").arg(std::min(m_server.ramMb, 1024)),
        QString("-Xmx%1M").arg(m_server.ramMb),
        "-Dfile.encoding=UTF-8", "-Dstdout.encoding=UTF-8", "-Dstderr.encoding=UTF-8", "-Dstdin.encoding=UTF-8"}
        + (m_server.launch.isEmpty() ? QStringList{"-jar", "server.jar"} : m_server.launch) + QStringList{"nogui"});
}

void ServerProcess::sendCommand(const QString &command)
{
    QString c = command.trimmed();
    c.remove('\n').remove('\r');
    if (c.startsWith('/'))
        c.remove(0, 1);
    if (!c.isEmpty() && m_proc.state() == QProcess::Running)
        m_proc.write(c.toUtf8() + '\n');
}

void ServerProcess::stop()
{
    m_stopRequested = true;
    if (m_state != State::Starting && m_state != State::Running)
        return;
    setState(State::Stopping);
    m_stopTimer.start();
    sendCommand("stop");
}

void ServerProcess::kill()
{
    m_stopRequested = true;
    m_proc.kill();
}

void ServerProcess::read()
{
    m_buffer += m_decoder.decode(m_proc.readAll());
    qsizetype nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        QString l = m_buffer.left(nl);
        m_buffer.remove(0, nl + 1);
        if (l.endsWith('\r'))
            l.chop(1);
        handleLine(l);
    }
}

void ServerProcess::handleLine(const QString &raw)
{
    static const QRegularExpression ansi("\x1b\\[[0-9;?]*[A-Za-z]");
    QString text = raw;
    text.remove(ansi);
    emit line(text);

    // Сообщения чата тоже попадают в лог, поэтому шаблоны привязаны к началу сообщения.
    static const QRegularExpression done("(?:INFO\\]|\\]):? (?:\\[[^\\]]+\\]: )?Done \\([\\d.,]+ ?s\\)!");
    static const QRegularExpression joined("\\]: (\\S{1,32}) joined the game$");
    static const QRegularExpression left("\\]: (\\S{1,32}) left the game$");

    if (m_state == State::Starting && done.match(text).hasMatch()) {
        setState(State::Running);
        emit ready();
    } else if (const auto j = joined.match(text); j.hasMatch()) {
        if (!m_players.contains(j.captured(1)))
            m_players << j.captured(1);
        emit playersChanged();
    } else if (const auto l = left.match(text); l.hasMatch()) {
        m_players.removeAll(l.captured(1));
        emit playersChanged();
    } else if (text.contains("FAILED TO BIND TO PORT")) {
        m_hint = tr("Порт %1 занят другой программой").arg(m_port);
    } else if (text.contains("OutOfMemoryError") || text.contains("Could not reserve enough space")) {
        m_hint = tr("Серверу не хватило памяти. Поменяй её объём в настройках");
    } else if (text.contains("UnsupportedClassVersionError")) {
        m_hint = tr("Этому серверу нужна более новая Java");
    }
}

void ServerProcess::onExit(int code, QProcess::ExitStatus status)
{
    read();
    if (!m_buffer.isEmpty()) {
        const QString rest = m_buffer;
        m_buffer.clear();
        handleLine(rest);
    }
    m_stopTimer.stop();
    m_players.clear();
    emit playersChanged();
    // Команду stop могли ввести в консоли или в игре: это штатная остановка.
    const bool wasRunning = m_state == State::Running;
    const bool bad = !m_stopRequested && (status == QProcess::CrashExit || code != 0 || !wasRunning);
    setState(State::Stopped);
    if (bad)
        emit failed(m_hint.isEmpty() ? tr("Сервер закрылся с ошибкой (код %1). Причина в последних строках консоли").arg(code)
                                     : m_hint);
}
