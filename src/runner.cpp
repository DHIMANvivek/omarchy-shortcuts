#include "runner.h"

#include <QProcess>
#include <QStandardPaths>

QString Runner::Result::message() const {
    const QString error = QString::fromUtf8(err).trimmed();
    if (!error.isEmpty())
        return error;
    const QString output = QString::fromUtf8(out).trimmed();
    return output.isEmpty() ? QStringLiteral("exited with code %1").arg(code) : output;
}

Runner::Result Runner::run(const QString &program, const QStringList &args, int timeoutMs) {
    Result result;
    if (QStandardPaths::findExecutable(program).isEmpty() && !program.contains('/')) {
        result.code = 127;
        result.err = QStringLiteral("%1 is not installed").arg(program).toUtf8();
        return result;
    }
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted(2000)) {
        result.code = 127;
        result.err = process.errorString().toUtf8();
        return result;
    }
    if (!process.waitForFinished(timeoutMs)) {
        process.kill();
        process.waitForFinished(1000);
        result.code = 124;
        result.err = QStringLiteral("%1 took too long and was stopped").arg(program).toUtf8();
        return result;
    }
    result.out = process.readAllStandardOutput();
    result.err = process.readAllStandardError();
    result.code = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : 128;
    return result;
}

bool Runner::detach(const QString &command) {
    return QProcess::startDetached("sh", {"-c", command});
}

bool Runner::inHyprland() const {
    return !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE");
}
