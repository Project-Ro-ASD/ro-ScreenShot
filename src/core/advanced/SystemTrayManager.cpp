#include "SystemTrayManager.hpp"

#include <QCoreApplication>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QGuiApplication>
#include <atomic>

namespace ro_screenshot {

namespace {
constexpr auto watcherService = "org.kde.StatusNotifierWatcher";
constexpr auto watcherPath = "/StatusNotifierWatcher";
constexpr auto watcherInterface = "org.kde.StatusNotifierWatcher";
constexpr auto itemObjectPath = "/StatusNotifierItem";

std::atomic<quint64> g_sniCounter{0};
} // namespace

StatusNotifierItemAdaptor::StatusNotifierItemAdaptor(SystemTrayManager *manager)
    : QDBusAbstractAdaptor(manager), m_manager(manager) {}

QString StatusNotifierItemAdaptor::category() const {
  return QStringLiteral("ApplicationStatus");
}

QString StatusNotifierItemAdaptor::id() const {
  return QStringLiteral("org.ro_asd.ro_screenshot");
}

QString StatusNotifierItemAdaptor::title() const {
  const QString displayName = QGuiApplication::applicationDisplayName();
  return displayName.isEmpty() ? QStringLiteral("Screenshot") : displayName;
}

QString StatusNotifierItemAdaptor::status() const {
  return QStringLiteral("Active");
}

quint32 StatusNotifierItemAdaptor::windowId() const { return 0U; }

QString StatusNotifierItemAdaptor::iconName() const {
  return QStringLiteral("org.ro_asd.ro_screenshot");
}

QString StatusNotifierItemAdaptor::overlayIconName() const { return {}; }

QString StatusNotifierItemAdaptor::attentionIconName() const { return {}; }

QString StatusNotifierItemAdaptor::attentionMovieName() const { return {}; }

QString StatusNotifierItemAdaptor::iconThemePath() const { return {}; }

bool StatusNotifierItemAdaptor::itemIsMenu() const { return false; }

QDBusObjectPath StatusNotifierItemAdaptor::menu() const {
  return QDBusObjectPath(QStringLiteral("/NO_DBUSMENU"));
}

void StatusNotifierItemAdaptor::Activate(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
  if (m_manager) {
    emit m_manager->toggleMainWindowRequested();
  }
}

void StatusNotifierItemAdaptor::SecondaryActivate(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
  if (m_manager) {
    emit m_manager->captureRegionRequested();
  }
}

void StatusNotifierItemAdaptor::ContextMenu(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
  if (m_manager) {
    emit m_manager->openLibraryRequested();
  }
}

void StatusNotifierItemAdaptor::Scroll(int delta, const QString &orientation) {
  Q_UNUSED(delta)
  Q_UNUSED(orientation)
}

SystemTrayManager::SystemTrayManager(QObject *parent)
    : QObject(parent), m_adaptor(new StatusNotifierItemAdaptor(this)) {}

SystemTrayManager::~SystemTrayManager() { hideTray(); }

bool SystemTrayManager::initTray() {
  if (m_isActive) {
    return true;
  }

  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    return false;
  }

  QDBusConnectionInterface *busIface = bus.interface();
  if (!busIface) {
    return false;
  }
  const QDBusReply<bool> watcherRegistered =
      busIface->isServiceRegistered(QString::fromLatin1(watcherService));
  if (!watcherRegistered.isValid() || !watcherRegistered.value()) {
    return false;
  }

  const quint64 instanceId = ++g_sniCounter;
  const QString serviceName = QStringLiteral("org.kde.StatusNotifierItem-%1-%2")
                                  .arg(QCoreApplication::applicationPid())
                                  .arg(instanceId);

  if (!bus.registerService(serviceName)) {
    return false;
  }

  const QString objectPath = QString::fromLatin1(itemObjectPath);
  if (!bus.registerObject(objectPath, this)) {
    bus.unregisterService(serviceName);
    return false;
  }

  QDBusMessage registerMsg = QDBusMessage::createMethodCall(
      QString::fromLatin1(watcherService), QString::fromLatin1(watcherPath),
      QString::fromLatin1(watcherInterface),
      QStringLiteral("RegisterStatusNotifierItem"));
  registerMsg << serviceName;

  const QDBusMessage reply = bus.call(registerMsg, QDBus::Block, 1000);
  if (reply.type() != QDBusMessage::ReplyMessage) {
    bus.unregisterObject(objectPath);
    bus.unregisterService(serviceName);
    return false;
  }

  m_serviceName = serviceName;
  m_isActive = true;
  emit activeChanged();
  return true;
}

void SystemTrayManager::hideTray() {
  const bool wasActive = m_isActive;
  if (!m_serviceName.isEmpty()) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
      bus.unregisterObject(QString::fromLatin1(itemObjectPath));
      bus.unregisterService(m_serviceName);
    }
    m_serviceName.clear();
  }
  m_isActive = false;
  if (wasActive) {
    emit activeChanged();
  }
}

bool SystemTrayManager::isActive() const { return m_isActive; }

bool SystemTrayManager::isTrayActive() const { return m_isActive; }

} // namespace ro_screenshot
