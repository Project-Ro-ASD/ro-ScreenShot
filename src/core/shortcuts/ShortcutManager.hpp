#pragma once

#include "core/Types.hpp"
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>

namespace ro_screenshot {

class ShortcutManager : public QObject {
  Q_OBJECT

public:
  explicit ShortcutManager(QObject *parent = nullptr);
  ~ShortcutManager() override = default;

  // Shortcut definition list
  QVector<ShortcutItem> shortcuts() const;
  ShortcutItem shortcut(ShortcutAction action) const;
  Q_INVOKABLE QString keySequence(ShortcutAction action) const;
  Q_INVOKABLE bool setKeySequence(ShortcutAction action,
                                  const QString &keySequence);

  // Conflict detection
  Q_INVOKABLE bool
  hasConflict(ShortcutAction action, const QString &candidateSequence,
              ShortcutAction *conflictingAction = nullptr) const;
  QVector<QPair<ShortcutAction, ShortcutAction>> allConflicts() const;

  // Reset
  Q_INVOKABLE void resetToDefaults();
  Q_INVOKABLE void resetShortcut(ShortcutAction action);

  // Exporters / Config Generators for Linux Desktop Environments & Window
  // Managers
  Q_INVOKABLE QString generateKdeShortcutsConfig() const;
  Q_INVOKABLE QString generateGnomeShortcutsScript() const;
  Q_INVOKABLE QString generateHyprlandConfig() const;
  Q_INVOKABLE QString generateSwayConfig() const;

  // Settings persistence
  void load();
  void save();

signals:
  void shortcutsChanged();

private:
  void initDefaultDefinitions();

  QMap<ShortcutAction, ShortcutItem> m_shortcuts;
  QSettings m_settings;
};

} // namespace ro_screenshot
