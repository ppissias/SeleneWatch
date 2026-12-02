#include "cli/cli_runner.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QTextStream>
#include <QtGui/QFont>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>

// Feature-62: console entry point for SeleneWatchCli.exe. Runs headless on
// Qt's offscreen platform so clip overview text renders without a desktop, and
// resolves QSettings identically to SeleneWatch.exe (read-only for --use-saved
// and --profile, including portable SeleneWatch.ini and SELENEWATCH_SETTINGS_NAME).

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR"))
    {
        const QString fontsDir = qEnvironmentVariable("WINDIR", QStringLiteral("C:/Windows")) + QStringLiteral("/Fonts");
        if (QFileInfo::exists(fontsDir))
            qputenv("QT_QPA_FONTDIR", fontsDir.toLocal8Bit());
    }
#endif

    QGuiApplication app(argc, argv);

#ifdef Q_OS_WIN
    const int fontId = QFontDatabase::addApplicationFont(
        qEnvironmentVariable("WINDIR", QStringLiteral("C:/Windows")) + QStringLiteral("/Fonts/segoeui.ttf"));
    if (fontId >= 0)
        app.setFont(QFont(QFontDatabase::applicationFontFamilies(fontId).front(), 9));
#endif

    QCoreApplication::setOrganizationName(QStringLiteral("SeleneWatch"));
    const QString settingsName = qEnvironmentVariable("SELENEWATCH_SETTINGS_NAME");
    QCoreApplication::setApplicationName(settingsName.isEmpty() ? QStringLiteral("SeleneWatch") : settingsName);

    // Match SeleneWatch.exe's portable SeleneWatch.ini lookup when not isolated.
    if (settingsName.isEmpty())
    {
        const QString portableIni = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("SeleneWatch.ini"));
        if (QFileInfo::exists(portableIni))
        {
            QSettings::setDefaultFormat(QSettings::IniFormat);
            QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, QCoreApplication::applicationDirPath());
        }
    }

    QTextStream out(stdout);
    QTextStream err(stderr);
    return runCli(app.arguments(), out, err);
}
