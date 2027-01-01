#include "ShortcutManager.hpp"
#include <QGuiApplication>

namespace ro_screenshot {

namespace {
constexpr const char *SHORTCUT_GROUP = "Shortcuts";

QString mapActionToCli(ShortcutAction action) {
  switch (action) {
  case ShortcutAction::CaptureRegion:
    return QStringLiteral("ro-screenshot --region");
  case ShortcutAction::CaptureFullscreen:
    return QStringLiteral("ro-screenshot --fullscreen");
  case ShortcutAction::CaptureWindow:
    return QStringLiteral("ro-screenshot --window");
  case ShortcutAction::CaptureLastRegion:
    return QStringLiteral("ro-screenshot --last-region");
  case ShortcutAction::CaptureRegionCopyOnly:
    return QStringLiteral("ro-screenshot --region --copy-only");
  case ShortcutAction::CaptureRegionSaveOnly:
    return QStringLiteral("ro-screenshot --region --save-only");
  case ShortcutAction::CaptureFullscreenDelayed:
    return QStringLiteral("ro-screenshot --fullscreen --delay 5");
  case ShortcutAction::CaptureWindowDelayed:
    return QStringLiteral("ro-screenshot --window --delay 5");
  case ShortcutAction::OpenGallery:
    return QStringLiteral("ro-screenshot --library");
  case ShortcutAction::OpenSettings:
    return QStringLiteral("ro-screenshot --settings");
  case ShortcutAction::ColorPicker:
    return QStringLiteral("ro-screenshot --color-picker");
  case ShortcutAction::ToggleRecording:
    return QStringLiteral("ro-screenshot --record");
  }
  return QStringLiteral("ro-screenshot");
}

QString mapActionToDesktopAction(ShortcutAction action) {
  switch (action) {
  case ShortcutAction::CaptureRegion:
    return QStringLiteral("CaptureRegion");
  case ShortcutAction::CaptureFullscreen:
    return QStringLiteral("CaptureFullscreen");
  case ShortcutAction::CaptureWindow:
    return QStringLiteral("CaptureWindow");
  case ShortcutAction::CaptureLastRegion:
    return QStringLiteral("CaptureLastRegion");
  case ShortcutAction::CaptureRegionCopyOnly:
    return QStringLiteral("CaptureRegionCopy");
  case ShortcutAction::CaptureRegionSaveOnly:
    return QStringLiteral("CaptureRegionSave");
  case ShortcutAction::CaptureFullscreenDelayed:
    return QStringLiteral("CaptureDelayed");
  case ShortcutAction::OpenGallery:
    return QStringLiteral("OpenLibrary");
  case ShortcutAction::OpenSettings:
    return QStringLiteral("OpenSettings");
  case ShortcutAction::CaptureWindowDelayed:
  case ShortcutAction::ColorPicker:
  case ShortcutAction::ToggleRecording:
    return {};
  }
  return {};
}
} // namespace

ShortcutManager::ShortcutManager(QObject *parent)
    : QObject(parent), m_settings("ro-asd", "ro-screenshot") {
  initDefaultDefinitions();
  load();
}

void ShortcutManager::initDefaultDefinitions() {
  m_shortcuts.insert(
      ShortcutAction::CaptureRegion,
      {ShortcutAction::CaptureRegion, QStringLiteral("region"),
       tr("Bölge Yakalama"), tr("Seçilen dikdörtgen alanı yakalar."),
       QStringLiteral("Ctrl+Shift+Print"), QStringLiteral("Ctrl+Shift+Print")});

  m_shortcuts.insert(ShortcutAction::CaptureFullscreen,
                     {ShortcutAction::CaptureFullscreen,
                      QStringLiteral("fullscreen"), tr("Tam Ekran Yakalama"),
                      tr("Tüm masaüstü ekranını yakalar."),
                      QStringLiteral("Print"), QStringLiteral("Print")});

  m_shortcuts.insert(ShortcutAction::CaptureWindow,
                     {ShortcutAction::CaptureWindow, QStringLiteral("window"),
                      tr("Pencere Yakalama"), tr("Aktif pencereyi yakalar."),
                      QStringLiteral("Alt+Print"),
                      QStringLiteral("Alt+Print")});

  m_shortcuts.insert(ShortcutAction::CaptureLastRegion,
                     {ShortcutAction::CaptureLastRegion,
                      QStringLiteral("last_region"), tr("Son Bölgeyi Yakala"),
                      tr("En son seçilen bölgeyi anında tekrar yakalar."),
                      QStringLiteral("Shift+Print"),
                      QStringLiteral("Shift+Print")});

  m_shortcuts.insert(
      ShortcutAction::CaptureRegionCopyOnly,
      {ShortcutAction::CaptureRegionCopyOnly,
       QStringLiteral("region_copy_only"), tr("Bölge (Yalnızca Pano)"),
       tr("Bölgeyi yakalar ve sadece panoya kopyalar."),
       QStringLiteral("Ctrl+Print"), QStringLiteral("Ctrl+Print")});

  m_shortcuts.insert(
      ShortcutAction::CaptureRegionSaveOnly,
      {ShortcutAction::CaptureRegionSaveOnly,
       QStringLiteral("region_save_only"), tr("Bölge (Yalnızca Disk)"),
       tr("Bölgeyi yakalar ve sadece diske kaydeder."),
       QStringLiteral("Meta+Print"), QStringLiteral("Meta+Print")});

  m_shortcuts.insert(
      ShortcutAction::CaptureFullscreenDelayed,
      {ShortcutAction::CaptureFullscreenDelayed,
       QStringLiteral("fullscreen_delayed"), tr("Gecikmeli Tam Ekran (5s)"),
       tr("5 saniye sonra tam ekran yakalar."),
       QStringLiteral("Ctrl+Alt+Print"), QStringLiteral("Ctrl+Alt+Print")});

  m_shortcuts.insert(
      ShortcutAction::CaptureWindowDelayed,
      {ShortcutAction::CaptureWindowDelayed, QStringLiteral("window_delayed"),
       tr("Gecikmeli Pencere (5s)"),
       tr("5 saniye sonra aktif pencereyi yakalar."),
       QStringLiteral("Alt+Shift+Print"), QStringLiteral("Alt+Shift+Print")});

  m_shortcuts.insert(
      ShortcutAction::OpenGallery,
      {ShortcutAction::OpenGallery, QStringLiteral("gallery"),
       tr("Galeriyi Aç"), tr("Ekran görüntüsü galeri ve kütüphanesini açar."),
       QStringLiteral("Meta+Shift+G"), QStringLiteral("Meta+Shift+G")});

  m_shortcuts.insert(
      ShortcutAction::OpenSettings,
      {ShortcutAction::OpenSettings, QStringLiteral("settings"),
       tr("Ayarları Aç"), tr("Uygulama ayarları penceresini açar."),
       QStringLiteral("Meta+Shift+S"), QStringLiteral("Meta+Shift+S")});

  m_shortcuts.insert(
      ShortcutAction::ColorPicker,
      {ShortcutAction::ColorPicker, QStringLiteral("color_picker"),
       tr("Renk Damlalığı (Color Picker)"),
       tr("Ekranda piksel renk kodunu kopyalar."),
       QStringLiteral("Meta+Shift+C"), QStringLiteral("Meta+Shift+C")});

  m_shortcuts.insert(
      ShortcutAction::ToggleRecording,
      {ShortcutAction::ToggleRecording, QStringLiteral("record"),
       tr("Ekran Kaydı Başlat/Durdur"),
       tr("Video veya GIF ekran kaydını başlatır ya da durdurur."),
       QStringLiteral("Ctrl+Shift+R"), QStringLiteral("Ctrl+Shift+R")});
}

void ShortcutManager::load() {
  m_settings.beginGroup(SHORTCUT_GROUP);
  for (auto it = m_shortcuts.begin(); it != m_shortcuts.end(); ++it) {
    const QString key = it.value().id;
    if (m_settings.contains(key)) {
      it.value().currentKeySequence = m_settings.value(key).toString();
    }
  }
  m_settings.endGroup();
}

void ShortcutManager::save() {
  m_settings.beginGroup(SHORTCUT_GROUP);
  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    m_settings.setValue(it.value().id, it.value().currentKeySequence);
  }
  m_settings.endGroup();
  m_settings.sync();
}

QVector<ShortcutItem> ShortcutManager::shortcuts() const {
  QVector<ShortcutItem> list;
  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    list.append(it.value());
  }
  return list;
}

ShortcutItem ShortcutManager::shortcut(ShortcutAction action) const {
  return m_shortcuts.value(action);
}

QString ShortcutManager::keySequence(ShortcutAction action) const {
  return m_shortcuts.value(action).currentKeySequence;
}

bool ShortcutManager::setKeySequence(ShortcutAction action,
                                     const QString &keySequence) {
  if (!m_shortcuts.contains(action)) {
    return false;
  }
  const QString trimmed = keySequence.trimmed();
  if (!trimmed.isEmpty()) {
    const QKeySequence parsed = QKeySequence::fromString(trimmed);
    if (parsed.isEmpty()) {
      return false;
    }
    m_shortcuts[action].currentKeySequence =
        parsed.toString(QKeySequence::PortableText);
  } else {
    m_shortcuts[action].currentKeySequence.clear();
  }
  save();
  emit shortcutsChanged();
  return true;
}

bool ShortcutManager::hasConflict(ShortcutAction action,
                                  const QString &candidateSequence,
                                  ShortcutAction *conflictingAction) const {
  if (candidateSequence.isEmpty()) {
    return false;
  }

  const QKeySequence candidate(candidateSequence);
  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    if (it.key() == action) {
      continue;
    }
    const QKeySequence current(it.value().currentKeySequence);
    if (!current.isEmpty() && current == candidate) {
      if (conflictingAction) {
        *conflictingAction = it.key();
      }
      return true;
    }
  }
  return false;
}

QVector<QPair<ShortcutAction, ShortcutAction>>
ShortcutManager::allConflicts() const {
  QVector<QPair<ShortcutAction, ShortcutAction>> conflicts;
  const auto keys = m_shortcuts.keys();
  for (qsizetype i = 0; i < keys.size(); ++i) {
    const auto seqA = QKeySequence(m_shortcuts[keys[i]].currentKeySequence);
    if (seqA.isEmpty())
      continue;
    for (qsizetype j = i + 1; j < keys.size(); ++j) {
      const auto seqB = QKeySequence(m_shortcuts[keys[j]].currentKeySequence);
      if (seqA == seqB) {
        conflicts.append(qMakePair(keys[i], keys[j]));
      }
    }
  }
  return conflicts;
}

void ShortcutManager::resetToDefaults() {
  for (auto it = m_shortcuts.begin(); it != m_shortcuts.end(); ++it) {
    it.value().currentKeySequence = it.value().defaultKeySequence;
  }
  save();
  emit shortcutsChanged();
}

void ShortcutManager::resetShortcut(ShortcutAction action) {
  if (m_shortcuts.contains(action)) {
    m_shortcuts[action].currentKeySequence =
        m_shortcuts[action].defaultKeySequence;
    save();
    emit shortcutsChanged();
  }
}

QString ShortcutManager::generateKdeShortcutsConfig() const {
  QString out;
  out += QStringLiteral("# KDE kglobalshortcutsrc snippet for ro-ScreenShot\n");
  out += QStringLiteral("[org.ro_asd.ro_screenshot.desktop]\n");
  const QString friendlyName = QGuiApplication::applicationDisplayName();
  out += QStringLiteral("_k_friendly_name=") + friendlyName + '\n';

  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    const QString desktopAction = mapActionToDesktopAction(it.key());
    const QString currentSeq = it.value().currentKeySequence.trimmed().isEmpty()
                                   ? QStringLiteral("none")
                                   : it.value().currentKeySequence.trimmed();
    if (desktopAction.isEmpty()) {
      out += QStringLiteral("# Custom command (%1, %2): %3\n")
                 .arg(it.value().name, currentSeq, mapActionToCli(it.key()));
      continue;
    }
    const QString defaultSeq = it.value().defaultKeySequence.trimmed().isEmpty()
                                   ? QStringLiteral("none")
                                   : it.value().defaultKeySequence.trimmed();
    out += QStringLiteral("%1=%2,%3,%4\n")
               .arg(desktopAction, currentSeq, defaultSeq, it.value().name);
    out += QStringLiteral("# Command: %1\n").arg(mapActionToCli(it.key()));
  }
  return out;
}

QString ShortcutManager::generateGnomeShortcutsScript() const {
  QString out;
  out += QStringLiteral("#!/usr/bin/env bash\n");
  out += QStringLiteral(
      "# GNOME Custom Shortcut Configurator for ro-ScreenShot\n\n");
  out += QStringLiteral("BASE_PATH=\"/org/gnome/settings-daemon/plugins/"
                        "media-keys/custom-keybindings\"\n");

  QStringList customPaths;

  const auto shellQuote = [](const QString &value) -> QString {
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'") + escaped + QStringLiteral("'");
  };

  const auto mapQtToGtk = [](const QString &seq) -> QString {
    const QString normalized =
        QKeySequence::fromString(seq).toString(QKeySequence::PortableText);
    const QStringList parts =
        normalized.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
      return {};
    }
    QString result;
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
      const QString mod = parts.at(i).trimmed();
      if (mod.compare(QStringLiteral("Ctrl"), Qt::CaseInsensitive) == 0) {
        result += QStringLiteral("<Control>");
      } else if (mod.compare(QStringLiteral("Shift"), Qt::CaseInsensitive) ==
                 0) {
        result += QStringLiteral("<Shift>");
      } else if (mod.compare(QStringLiteral("Alt"), Qt::CaseInsensitive) == 0) {
        result += QStringLiteral("<Alt>");
      } else if (mod.compare(QStringLiteral("Meta"), Qt::CaseInsensitive) ==
                 0) {
        result += QStringLiteral("<Super>");
      } else {
        result += QStringLiteral("<%1>").arg(mod);
      }
    }
    result += parts.last().trimmed();
    return result;
  };

  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    const QString customBinding =
        QStringLiteral("ro-screenshot-%1").arg(it.value().id);
    const QString gtkBinding = mapQtToGtk(it.value().currentKeySequence);
    const QString fullPath =
        QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/"
                       "custom-keybindings/%1/")
            .arg(customBinding);
    customPaths.append(shellQuote(fullPath));

    out += QStringLiteral("gsettings set "
                          "org.gnome.settings-daemon.plugins.media-keys.custom-"
                          "keybinding:$BASE_PATH/%1/ name %2\n")
               .arg(customBinding, shellQuote(it.value().name));
    out += QStringLiteral("gsettings set "
                          "org.gnome.settings-daemon.plugins.media-keys.custom-"
                          "keybinding:$BASE_PATH/%1/ command %2\n")
               .arg(customBinding, shellQuote(mapActionToCli(it.key())));
    out += QStringLiteral("gsettings set "
                          "org.gnome.settings-daemon.plugins.media-keys.custom-"
                          "keybinding:$BASE_PATH/%1/ binding %2\n\n")
               .arg(customBinding, shellQuote(gtkBinding));
  }

  out += QStringLiteral(
      "EXISTING=$(gsettings get org.gnome.settings-daemon.plugins."
      "media-keys custom-keybindings)\n"
      "if [ \"$EXISTING\" = \"@as []\" ] || [ \"$EXISTING\" = \"[]\" ] || "
      "[ -z \"$EXISTING\" ]; then\n"
      "  UPDATED=\"[]\"\n"
      "else\n"
      "  UPDATED=\"$EXISTING\"\n"
      "fi\n"
      "RO_PATHS=(\n");
  for (const QString &quotedPath : customPaths) {
    out += QStringLiteral("  %1\n").arg(quotedPath);
  }
  out += QStringLiteral(
      ")\n"
      "for ITEM in \"${RO_PATHS[@]}\"; do\n"
      "  case \"$UPDATED\" in\n"
      "    *\"'$ITEM'\"*|*\"\\\"$ITEM\\\"\"*) ;;\n"
      "    *)\n"
      "      if [ \"$UPDATED\" = \"[]\" ]; then\n"
      "        UPDATED=\"['$ITEM']\"\n"
      "      else\n"
      "        UPDATED=\"${UPDATED%]}, '$ITEM']\"\n"
      "      fi\n"
      "      ;;\n"
      "  esac\n"
      "done\n"
      "gsettings set org.gnome.settings-daemon.plugins.media-keys "
      "custom-keybindings \"$UPDATED\"\n");
  return out;
}

QString ShortcutManager::generateHyprlandConfig() const {
  QString out;
  out += QStringLiteral("# Hyprland Keybindings for ro-ScreenShot\n");
  out +=
      QStringLiteral("# Add these lines to ~/.config/hypr/hyprland.conf\n\n");

  const auto mapQtToHypr = [](const QString &seq) -> QString {
    const QStringList parts = seq.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
      return QStringLiteral(", ");
    }
    QStringList mods;
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
      const QString mod = parts.at(i).trimmed();
      if (mod.compare(QStringLiteral("Ctrl"), Qt::CaseInsensitive) == 0) {
        mods.append(QStringLiteral("CONTROL"));
      } else if (mod.compare(QStringLiteral("Shift"), Qt::CaseInsensitive) ==
                 0) {
        mods.append(QStringLiteral("SHIFT"));
      } else if (mod.compare(QStringLiteral("Alt"), Qt::CaseInsensitive) == 0) {
        mods.append(QStringLiteral("ALT"));
      } else if (mod.compare(QStringLiteral("Meta"), Qt::CaseInsensitive) ==
                 0) {
        mods.append(QStringLiteral("SUPER"));
      } else {
        mods.append(mod.toUpper());
      }
    }
    const QString key = parts.last().trimmed();
    return mods.join(QLatin1Char(' ')) + QStringLiteral(", ") + key;
  };

  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    const QString seq = it.value().currentKeySequence.trimmed();
    if (seq.isEmpty()) {
      continue;
    }
    out += QStringLiteral("bind = %1, exec, %2\n")
               .arg(mapQtToHypr(seq), mapActionToCli(it.key()));
  }
  return out;
}

QString ShortcutManager::generateSwayConfig() const {
  QString out;
  out += QStringLiteral("# Sway Keybindings for ro-ScreenShot\n");
  out += QStringLiteral("# Add these lines to ~/.config/sway/config\n\n");

  const auto mapQtToSway = [](const QString &seq) -> QString {
    QString res = seq;
    res.replace("Meta", "Mod4");
    res.replace("Alt", "Mod1");
    return res;
  };

  for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
    const QString seq = it.value().currentKeySequence.trimmed();
    if (seq.isEmpty()) {
      continue;
    }
    out += QStringLiteral("bindsym %1 exec %2\n")
               .arg(mapQtToSway(seq), mapActionToCli(it.key()));
  }
  return out;
}

} // namespace ro_screenshot
