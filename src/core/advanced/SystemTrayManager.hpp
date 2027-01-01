#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>

namespace ro_screenshot {

class SystemTrayManager;

class StatusNotifierItemAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")

  Q_PROPERTY(QString Category READ category)
  Q_PROPERTY(QString Id READ id)
  Q_PROPERTY(QString Title READ title)
  Q_PROPERTY(QString Status READ status)
  Q_PROPERTY(quint32 WindowId READ windowId)
  Q_PROPERTY(QString IconName READ iconName)
  Q_PROPERTY(QString OverlayIconName READ overlayIconName)
  Q_PROPERTY(QString AttentionIconName READ attentionIconName)
  Q_PROPERTY(QString AttentionMovieName READ attentionMovieName)
  Q_PROPERTY(QString IconThemePath READ iconThemePath)
  Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
  Q_PROPERTY(QDBusObjectPath Menu READ menu)

public:
  explicit StatusNotifierItemAdaptor(SystemTrayManager *manager);
  ~StatusNotifierItemAdaptor() override = default;

  QString category() const;
  QString id() const;
  QString title() const;
  QString status() const;
  quint32 windowId() const;
  QString iconName() const;
  QString overlayIconName() const;
  QString attentionIconName() const;
  QString attentionMovieName() const;
  QString iconThemePath() const;
  bool itemIsMenu() const;
  QDBusObjectPath menu() const;

public slots:
  Q_NOREPLY void Activate(int x, int y);
  Q_NOREPLY void SecondaryActivate(int x, int y);
  Q_NOREPLY void ContextMenu(int x, int y);
  Q_NOREPLY void Scroll(int delta, const QString &orientation);

signals:
  void NewTitle();
  void NewIcon();
  void NewStatus(const QString &status);

private:
  SystemTrayManager *m_manager{nullptr};
};

class SystemTrayManager : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)

public:
  explicit SystemTrayManager(QObject *parent = nullptr);
  ~SystemTrayManager() override;

  bool initTray();
  void hideTray();
  bool isActive() const;
  bool isTrayActive() const;

signals:
  void activeChanged();
  void toggleMainWindowRequested();
  void captureRegionRequested();
  void captureFullscreenRequested();
  void captureWindowRequested();
  void openLibraryRequested();
  void openSettingsRequested();
  void quitRequested();

private:
  friend class StatusNotifierItemAdaptor;

  StatusNotifierItemAdaptor *m_adaptor{nullptr};
  QString m_serviceName;
  bool m_isActive{false};
};

} // namespace ro_screenshot
