#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

#include "ApiClient.h"
#include "AppMainWindow.h"
#include "AppState.h"

int main(int argc, char *argv[]) {
  QApplication app(argc, argv);
  app.setApplicationName("musicserver-qt");
  app.setOrganizationName("musicserver");

  QCommandLineParser parser;
  parser.addHelpOption();
  QCommandLineOption configOpt(QStringList() << "c" << "config",
                               "Path to musicserver YAML config file", "path");
  parser.addOption(configOpt);
  parser.process(app);

  QString configPath = parser.value("config");
  if (configPath.isEmpty()) {
    configPath = QSettings().value("serverConfigPath").toString();
  }
  if (configPath.isEmpty()) {
    configPath = QDir::homePath() + "/.config/musicserver.yaml";
  }

  ApiClient *apiClient = ApiClient::instance();
  if (!apiClient->initializeFromConfigFile(configPath)) {
    fprintf(stderr, "Failed to initialize backend from config: %s\n",
            qPrintable(configPath));
    return 1;
  }

  AppMainWindow window;
  window.show();

  QStringList files;
  const QStringList args = parser.positionalArguments();
  for (const QString &arg : args) {
    const QFileInfo info(arg);
    if (info.isFile()) {
      files.append(info.absoluteFilePath());
      continue;
    }

    const QUrl url(arg);
    if (url.isValid() && url.scheme() == "file") {
      const QFileInfo urlInfo(url.toLocalFile());
      if (urlInfo.isFile()) {
        files.append(urlInfo.absoluteFilePath());
      } else {
        qWarning() << "File does not exist:" << arg;
      }
    } else {
      qWarning() << "Unsupported URL:" << arg;
    }
  }
  window.playFiles(files);

  return app.exec();
}
