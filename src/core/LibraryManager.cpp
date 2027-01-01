#include "core/LibraryManager.hpp"
#include "core/advanced/DuplicateCleaner.hpp"
#include "core/advanced/ImageDiffEngine.hpp"
#include "core/advanced/MetadataSanitizer.hpp"
#include "core/advanced/MockupFrameGenerator.hpp"
#include "core/advanced/OcrEngine.hpp"
#include "core/advanced/PaletteExtractor.hpp"
#include "core/advanced/PdfReportGenerator.hpp"
#include "core/advanced/TableExtractor.hpp"

#include <QBuffer>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMetaObject>
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace ro_screenshot {

namespace {
QString metadataDirectoryPath() {
  QString dir =
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  if (dir.isEmpty()) {
    dir = QDir::homePath() + QStringLiteral("/.config/ro-screenshot");
  }
  return dir;
}
} // namespace

LibraryManager::LibraryManager(SettingsManager *settings, QObject *parent)
    : QAbstractListModel(parent), m_settings(settings),
      m_cache(std::make_shared<ThumbnailCache>()) {

  // Serialize scans so rapid refresh() calls never race on ThumbnailCache.
  m_scanPool.setMaxThreadCount(1);

  loadMetadata();

  m_refreshDebounceTimer.setSingleShot(true);
  m_refreshDebounceTimer.setInterval(150);
  connect(&m_refreshDebounceTimer, &QTimer::timeout, this,
          &LibraryManager::refresh);

  if (m_settings) {
    connect(m_settings, &SettingsManager::saveDirectoryChanged, this,
            &LibraryManager::onSaveDirectorySettingChanged);
    onSaveDirectorySettingChanged();
  }

  connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
          &LibraryManager::onDirectoryChanged);
}

LibraryManager::~LibraryManager() {
  m_refreshDebounceTimer.stop();
  saveMetadata();
  if (m_currentCancelFlag) {
    m_currentCancelFlag->store(true, std::memory_order_relaxed);
  }
  m_scanPool.waitForDone();
}

void LibraryManager::loadMetadata() {
  const QString metaPath =
      metadataDirectoryPath() + QStringLiteral("/library_meta.json");
  QFile f(metaPath);
  if (!f.open(QIODevice::ReadOnly))
    return;

  QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
  f.close();

  m_itemTags.clear();
  QJsonObject tagsObj = root["tags"].toObject();
  for (auto it = tagsObj.begin(); it != tagsObj.end(); ++it) {
    QJsonArray arr = it.value().toArray();
    QStringList tagList;
    for (const auto &v : arr) {
      tagList.append(v.toString());
    }
    m_itemTags.insert(it.key(), tagList);
  }

  m_favoritePaths.clear();
  QJsonArray favArr = root["favorites"].toArray();
  for (const auto &v : favArr) {
    m_favoritePaths.insert(v.toString());
  }
}

void LibraryManager::saveMetadata() {
  const QString dir = metadataDirectoryPath();
  QDir().mkpath(dir);
  const QString metaPath = dir + QStringLiteral("/library_meta.json");

  QJsonObject root;
  QJsonObject tagsObj;
  for (auto it = m_itemTags.begin(); it != m_itemTags.end(); ++it) {
    QJsonArray arr;
    for (const QString &t : it.value()) {
      arr.append(t);
    }
    tagsObj[it.key()] = arr;
  }
  root["tags"] = tagsObj;

  QJsonArray favArr;
  for (const QString &p : m_favoritePaths) {
    favArr.append(p);
  }
  root["favorites"] = favArr;

  QSaveFile f(metaPath);
  if (f.open(QIODevice::WriteOnly)) {
    const QByteArray payload = QJsonDocument(root).toJson();
    if (f.write(payload) == payload.size()) {
      f.commit();
    } else {
      f.cancelWriting();
    }
  }
}

int LibraryManager::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return static_cast<int>(m_filteredItems.size());
}

QVariant LibraryManager::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 ||
      index.row() >= static_cast<int>(m_filteredItems.size())) {
    return {};
  }

  const auto &item = m_filteredItems.at(index.row());
  switch (role) {
  case FileNameRole:
    return item.fileName;
  case FilePathRole:
    return item.filePath;
  case FileSizeRole:
    return item.fileSize;
  case FormattedSizeRole:
    return item.formattedSize;
  case FileDateRole:
    return item.createdAt;
  case FormattedDateRole:
    return item.formattedDate;
  case ResolutionRole:
    return item.resolution;
  case WidthRole:
    return item.width;
  case HeightRole:
    return item.height;
  case ThumbnailUrlRole:
    return item.thumbnailUrl;
  case IsSelectedRole:
    return m_selectedPaths.contains(item.filePath);
  case FormatRole: {
    QString suffix = QFileInfo(item.filePath).suffix().toUpper();
    return suffix.isEmpty() ? "PNG" : suffix;
  }
  case TagsRole:
    return m_itemTags.value(item.filePath);
  case IsFavoriteRole:
    return m_favoritePaths.contains(item.filePath);
  default:
    return {};
  }
}

QHash<int, QByteArray> LibraryManager::roleNames() const {
  return {{FileNameRole, "fileName"},
          {FilePathRole, "filePath"},
          {FileSizeRole, "fileSize"},
          {FormattedSizeRole, "formattedSize"},
          {FileDateRole, "fileDate"},
          {FormattedDateRole, "formattedDate"},
          {ResolutionRole, "resolution"},
          {WidthRole, "width"},
          {HeightRole, "height"},
          {ThumbnailUrlRole, "thumbnailUrl"},
          {IsSelectedRole, "isSelected"},
          {FormatRole, "format"},
          {TagsRole, "tags"},
          {IsFavoriteRole, "isFavorite"}};
}

int LibraryManager::count() const {
  return static_cast<int>(m_filteredItems.size());
}

QString LibraryManager::searchQuery() const { return m_searchQuery; }

void LibraryManager::setSearchQuery(const QString &query) {
  if (m_searchQuery != query) {
    m_searchQuery = query;
    emit searchQueryChanged();
    filterAndSortItems();
  }
}

int LibraryManager::dateFilter() const { return m_dateFilter; }

void LibraryManager::setDateFilter(int filter) {
  if (m_dateFilter != filter) {
    m_dateFilter = filter;
    emit dateFilterChanged();
    filterAndSortItems();
  }
}

int LibraryManager::formatFilter() const { return m_formatFilter; }

void LibraryManager::setFormatFilter(int filter) {
  if (m_formatFilter != filter) {
    m_formatFilter = filter;
    emit formatFilterChanged();
    filterAndSortItems();
  }
}

QString LibraryManager::tagFilter() const { return m_tagFilter; }

void LibraryManager::setTagFilter(const QString &tag) {
  if (m_tagFilter != tag) {
    m_tagFilter = tag;
    emit tagFilterChanged();
    filterAndSortItems();
  }
}

bool LibraryManager::favoritesOnly() const { return m_favoritesOnly; }

void LibraryManager::setFavoritesOnly(bool favOnly) {
  if (m_favoritesOnly != favOnly) {
    m_favoritesOnly = favOnly;
    emit favoritesOnlyChanged();
    filterAndSortItems();
  }
}

QStringList LibraryManager::allTags() const {
  QSet<QString> uniqueTags;
  for (const auto &tags : m_itemTags) {
    for (const auto &t : tags) {
      if (!t.trimmed().isEmpty()) {
        uniqueTags.insert(t.trimmed());
      }
    }
  }
  QStringList list = uniqueTags.values();
  list.sort();
  return list;
}

int LibraryManager::sortOrder() const { return m_sortOrder; }

void LibraryManager::setSortOrder(int order) {
  if (m_sortOrder != order) {
    m_sortOrder = order;
    emit sortOrderChanged();
    filterAndSortItems();
  }
}

bool LibraryManager::isScanning() const { return m_isScanning; }
QString LibraryManager::scanState() const { return m_scanState; }
int LibraryManager::scanProgress() const { return m_scanProgress; }

QString LibraryManager::totalStorageSize() const {
  return formatFileSize(m_totalBytes);
}

int LibraryManager::selectedCount() const {
  return static_cast<int>(m_selectedPaths.size());
}

bool LibraryManager::canUndoTrash() const { return m_trashManager.canUndo(); }

QString LibraryManager::lastTrashedFileName() const {
  return m_lastTrashedFileName;
}

QString LibraryManager::errorMessage() const { return m_errorMessage; }

void LibraryManager::onSaveDirectorySettingChanged() {
  if (!m_settings) {
    return;
  }
  QString dir = m_settings->saveDirectory();
  if (QDir(dir).exists()) {
    updateWatchers({dir});
  }
  refresh();
}

void LibraryManager::onDirectoryChanged(const QString & /*path*/) {
  m_refreshDebounceTimer.start();
}

void LibraryManager::updateWatchers(const QStringList &directories) {
  if (!m_watcher.directories().isEmpty()) {
    m_watcher.removePaths(m_watcher.directories());
  }
  QStringList validDirs;
  for (const auto &d : directories) {
    if (QDir(d).exists()) {
      validDirs.append(d);
    }
  }
  if (!validDirs.isEmpty()) {
    m_watcher.addPaths(validDirs);
  }
}

void LibraryManager::refresh() {
  if (!m_settings) {
    return;
  }

  m_refreshDebounceTimer.stop();

  QString targetDir = m_settings->saveDirectory();
  if (!QDir(targetDir).exists()) {
    QDir().mkpath(targetDir);
  }

  // Cancel any running scan
  if (m_currentCancelFlag) {
    m_currentCancelFlag->store(true, std::memory_order_relaxed);
  }

  m_currentGeneration++;
  m_currentCancelFlag = std::make_shared<std::atomic<bool>>(false);

  m_isScanning = true;
  m_scanState = "scanning";
  m_scanProgress = 0;
  emit isScanningChanged();
  emit scanStateChanged();
  emit scanProgressChanged();

  auto *worker = new ScanWorker(
      m_currentGeneration, targetDir, m_cache, m_currentCancelFlag, this,
      [this](int count) { onScanProgress(count); },
      [this](const ScanResult &result) { onScanFinished(result); });

  m_scanPool.start(worker);
}

bool LibraryManager::waitForScan(int timeoutMs) {
  if (!m_isScanning) {
    return true;
  }
  QElapsedTimer timer;
  timer.start();
  while (m_isScanning && timer.elapsed() < timeoutMs) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    QThread::msleep(5);
  }
  return !m_isScanning;
}

void LibraryManager::onScanProgress(int count) {
  m_scanProgress = count;
  emit scanProgressChanged();
}

void LibraryManager::onScanFinished(const ro_screenshot::ScanResult &result) {
  if (result.generation != m_currentGeneration) {
    return;
  }

  m_isScanning = false;
  if (!result.success) {
    m_scanState = "error";
    setErrorMessage(result.errorMessage);
    emit scanStateChanged();
    emit isScanningChanged();
    return;
  }

  m_scanState = "idle";
  clearErrorMessage();
  emit scanStateChanged();
  emit isScanningChanged();

  m_allItems = result.items;
  m_totalBytes = result.totalBytes;
  emit totalStorageSizeChanged();

  // Prune stale paths that no longer exist
  QSet<QString> existingPaths;
  existingPaths.reserve(m_allItems.size());
  for (const auto &item : m_allItems) {
    existingPaths.insert(item.filePath);
  }

  bool selectionPruned = false;
  for (auto it = m_selectedPaths.begin(); it != m_selectedPaths.end();) {
    if (!existingPaths.contains(*it)) {
      it = m_selectedPaths.erase(it);
      selectionPruned = true;
    } else {
      ++it;
    }
  }
  if (selectionPruned) {
    emit selectionChanged();
  }

  bool metadataPruned = false;
  bool tagsPruned = false;
  for (auto it = m_itemTags.begin(); it != m_itemTags.end();) {
    if (!existingPaths.contains(it.key()) && !QFileInfo::exists(it.key())) {
      it = m_itemTags.erase(it);
      metadataPruned = true;
      tagsPruned = true;
    } else {
      ++it;
    }
  }
  for (auto it = m_favoritePaths.begin(); it != m_favoritePaths.end();) {
    if (!existingPaths.contains(*it) && !QFileInfo::exists(*it)) {
      it = m_favoritePaths.erase(it);
      metadataPruned = true;
    } else {
      ++it;
    }
  }
  if (metadataPruned) {
    saveMetadata();
  }
  if (tagsPruned) {
    emit tagsChanged();
  }

  updateWatchers(result.discoveredDirectories);
  filterAndSortItems();
}

void LibraryManager::filterAndSortItems() {
  beginResetModel();
  m_filteredItems.clear();

  for (const auto &item : m_allItems) {
    if (passesFilter(item)) {
      m_filteredItems.append(item);
    }
  }

  switch (m_sortOrder) {
  case NewestFirst:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.createdAt > b.createdAt;
              });
    break;
  case OldestFirst:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.createdAt < b.createdAt;
              });
    break;
  case NameAsc:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.fileName.localeAwareCompare(b.fileName) < 0;
              });
    break;
  case NameDesc:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.fileName.localeAwareCompare(b.fileName) > 0;
              });
    break;
  case SizeDesc:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.fileSize > b.fileSize;
              });
    break;
  case SizeAsc:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return a.fileSize < b.fileSize;
              });
    break;
  case ResolutionDesc:
    std::sort(m_filteredItems.begin(), m_filteredItems.end(),
              [](const ScreenshotItem &a, const ScreenshotItem &b) {
                return (static_cast<qint64>(a.width) * a.height) >
                       (static_cast<qint64>(b.width) * b.height);
              });
    break;
  default:
    break;
  }

  endResetModel();
  emit countChanged();
}

bool LibraryManager::passesFilter(const ScreenshotItem &item) const {
  if (!m_searchQuery.isEmpty()) {
    if (!item.fileName.contains(m_searchQuery, Qt::CaseInsensitive)) {
      return false;
    }
  }

  // Tag filter
  if (!m_tagFilter.isEmpty()) {
    QStringList tags = m_itemTags.value(item.filePath);
    if (!tags.contains(m_tagFilter, Qt::CaseInsensitive)) {
      return false;
    }
  }

  // Favorites filter
  if (m_favoritesOnly) {
    if (!m_favoritePaths.contains(item.filePath)) {
      return false;
    }
  }

  // Format filter
  if (m_formatFilter > 0) {
    QString ext = QFileInfo(item.filePath).suffix().toLower();
    if (m_formatFilter == 1 && ext != "png") {
      return false;
    }
    if (m_formatFilter == 2 && ext != "jpg" && ext != "jpeg") {
      return false;
    }
    if (m_formatFilter == 3 && ext != "webp") {
      return false;
    }
  }

  // Date filter
  const auto filter = static_cast<DateFilter>(m_dateFilter);
  if (filter == DateFilter::All) {
    return true;
  }

  QDate itemDate = item.createdAt.date();
  QDate today = QDate::currentDate();

  switch (filter) {
  case DateFilter::All:
    return true;
  case DateFilter::Today:
    return itemDate == today;
  case DateFilter::Yesterday:
    return itemDate == today.addDays(-1);
  case DateFilter::ThisWeek: {
    int dayOfWeek = today.dayOfWeek();
    QDate startOfWeek = today.addDays(-(dayOfWeek - 1));
    QDate endOfWeek = startOfWeek.addDays(6);
    return itemDate >= startOfWeek && itemDate <= endOfWeek;
  }
  case DateFilter::Last7Days:
    return itemDate >= today.addDays(-6) && itemDate <= today;
  case DateFilter::ThisMonth:
    return itemDate.month() == today.month() && itemDate.year() == today.year();
  }
  return true;
}

void LibraryManager::addTag(int row, const QString &tag) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()) ||
      tag.trimmed().isEmpty())
    return;
  QString path = m_filteredItems[row].filePath;
  QString cleanTag = tag.trimmed();
  QStringList tags = m_itemTags.value(path);
  if (!tags.contains(cleanTag)) {
    tags.append(cleanTag);
    m_itemTags[path] = tags;
    saveMetadata();
    emit tagsChanged();
    emit dataChanged(index(row, 0), index(row, 0), {TagsRole});
  }
}

void LibraryManager::removeTag(int row, const QString &tag) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return;
  QString path = m_filteredItems[row].filePath;
  QStringList tags = m_itemTags.value(path);
  if (tags.removeAll(tag) > 0) {
    if (tags.isEmpty()) {
      m_itemTags.remove(path);
    } else {
      m_itemTags[path] = tags;
    }
    saveMetadata();
    emit tagsChanged();
    if (!m_tagFilter.isEmpty()) {
      filterAndSortItems();
    } else {
      emit dataChanged(index(row, 0), index(row, 0), {TagsRole});
    }
  }
}

QStringList LibraryManager::getTags(int row) const {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return {};
  return m_itemTags.value(m_filteredItems[row].filePath);
}

void LibraryManager::toggleFavorite(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return;
  QString path = m_filteredItems[row].filePath;
  if (m_favoritePaths.contains(path)) {
    m_favoritePaths.remove(path);
  } else {
    m_favoritePaths.insert(path);
  }
  saveMetadata();
  if (m_favoritesOnly) {
    filterAndSortItems();
  } else {
    emit dataChanged(index(row, 0), index(row, 0), {IsFavoriteRole});
  }
}

bool LibraryManager::isFavorite(int row) const {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return false;
  return m_favoritePaths.contains(m_filteredItems[row].filePath);
}

bool LibraryManager::deleteItem(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return false;
  }
  QString path = m_filteredItems.at(row).filePath;
  return deleteItemByPath(path);
}

bool LibraryManager::deleteItemByPath(const QString &path) {
  if (!m_settings) {
    return false;
  }

  QString root = m_settings->saveDirectory();
  QString err;
  if (m_trashManager.trashFile(path, root, &err)) {
    clearErrorMessage();
    m_lastTrashedFileName = QFileInfo(path).fileName();
    emit lastTrashedChanged();
    emit canUndoTrashChanged();
    emit itemTrashed(path);
    emit itemDeleted(path);

    if (m_selectedPaths.remove(path)) {
      emit selectionChanged();
    }

    refresh();
    return true;
  }

  setErrorMessage(err);
  return false;
}

bool LibraryManager::undoLastTrash() {
  QString restoredPath;
  QString err;
  if (m_trashManager.undoLastTrash(&restoredPath, &err)) {
    clearErrorMessage();
    const QString nextLast = m_trashManager.lastTrashedRecord().fileName;
    if (m_lastTrashedFileName != nextLast) {
      m_lastTrashedFileName = nextLast;
      emit lastTrashedChanged();
    }
    emit canUndoTrashChanged();
    emit itemRestored(restoredPath);
    emit operationCompleted(
        tr("File restored: %1").arg(QFileInfo(restoredPath).fileName()));
    refresh();
    return true;
  }

  const QString nextLast = m_trashManager.lastTrashedRecord().fileName;
  if (m_lastTrashedFileName != nextLast) {
    m_lastTrashedFileName = nextLast;
    emit lastTrashedChanged();
  }
  emit canUndoTrashChanged();
  setErrorMessage(err);
  return false;
}

bool LibraryManager::permanentDeleteItem(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()) ||
      !m_settings) {
    return false;
  }

  QString path = m_filteredItems.at(row).filePath;
  QString root = m_settings->saveDirectory();
  QString err;

  if (m_trashManager.permanentDelete(path, root, &err)) {
    clearErrorMessage();
    emit itemDeleted(path);
    if (m_selectedPaths.remove(path)) {
      emit selectionChanged();
    }
    bool metaChanged = false;
    if (m_itemTags.remove(path) > 0) {
      metaChanged = true;
      emit tagsChanged();
    }
    if (m_favoritePaths.remove(path)) {
      metaChanged = true;
    }
    if (metaChanged) {
      saveMetadata();
    }
    refresh();
    return true;
  }

  setErrorMessage(err);
  return false;
}

bool LibraryManager::copyToClipboard(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return false;
  }

  QString path = m_filteredItems.at(row).filePath;
  QImage img(path);
  if (!img.isNull()) {
    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->setImage(img);
    emit operationCompleted("Görsel panoya kopyalandı.");
    return true;
  }
  return false;
}

void LibraryManager::openInFolder(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return;
  }

  QString path = m_filteredItems.at(row).filePath;
  m_trashManager.showInFolder(path);
}

void LibraryManager::openFile(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return;
  }

  QString path = m_filteredItems.at(row).filePath;
  QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString LibraryManager::getFilePath(int row) const {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return {};
  }
  return m_filteredItems.at(row).filePath;
}

QVariantMap LibraryManager::getItem(int row) const {
  QVariantMap map;
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return map;
  }
  const auto &item = m_filteredItems.at(row);
  map["fileName"] = item.fileName;
  map["filePath"] = item.filePath;
  map["fileSize"] = item.fileSize;
  map["formattedSize"] = item.formattedSize;
  map["formattedDate"] = item.formattedDate;
  map["resolution"] = item.resolution;
  map["width"] = item.width;
  map["height"] = item.height;
  map["thumbnailUrl"] = item.thumbnailUrl;
  map["isSelected"] = m_selectedPaths.contains(item.filePath);
  map["tags"] = m_itemTags.value(item.filePath);
  map["isFavorite"] = m_favoritePaths.contains(item.filePath);
  return map;
}

void LibraryManager::toggleSelection(int row) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return;
  }
  QString path = m_filteredItems.at(row).filePath;
  if (m_selectedPaths.contains(path)) {
    m_selectedPaths.remove(path);
  } else {
    m_selectedPaths.insert(path);
  }
  emit dataChanged(index(row, 0), index(row, 0), {IsSelectedRole});
  emit selectionChanged();
}

void LibraryManager::selectAll() {
  m_selectedPaths.clear();
  for (const auto &item : m_filteredItems) {
    m_selectedPaths.insert(item.filePath);
  }
  if (!m_filteredItems.isEmpty()) {
    emit dataChanged(index(0, 0),
                     index(static_cast<int>(m_filteredItems.size()) - 1, 0),
                     {IsSelectedRole});
  }
  emit selectionChanged();
}

void LibraryManager::clearSelection() {
  m_selectedPaths.clear();
  if (!m_filteredItems.isEmpty()) {
    emit dataChanged(index(0, 0),
                     index(static_cast<int>(m_filteredItems.size()) - 1, 0),
                     {IsSelectedRole});
  }
  emit selectionChanged();
}

bool LibraryManager::isSelected(int row) const {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size())) {
    return false;
  }
  return m_selectedPaths.contains(m_filteredItems.at(row).filePath);
}

QList<int> LibraryManager::selectedRows() const {
  QList<int> rows;
  for (int i = 0; i < static_cast<int>(m_filteredItems.size()); ++i) {
    if (m_selectedPaths.contains(m_filteredItems.at(i).filePath)) {
      rows.append(i);
    }
  }
  return rows;
}

QStringList LibraryManager::orderedSelectedPaths() const {
  QStringList ordered;
  ordered.reserve(m_selectedPaths.size());
  QSet<QString> seen;
  seen.reserve(m_selectedPaths.size());

  for (const auto &item : m_filteredItems) {
    if (m_selectedPaths.contains(item.filePath) &&
        !seen.contains(item.filePath)) {
      ordered.append(item.filePath);
      seen.insert(item.filePath);
    }
  }
  if (seen.size() < m_selectedPaths.size()) {
    for (const auto &item : m_allItems) {
      if (m_selectedPaths.contains(item.filePath) &&
          !seen.contains(item.filePath)) {
        ordered.append(item.filePath);
        seen.insert(item.filePath);
      }
    }
  }
  if (seen.size() < m_selectedPaths.size()) {
    QStringList remaining;
    for (const auto &path : m_selectedPaths) {
      if (!seen.contains(path)) {
        remaining.append(path);
      }
    }
    remaining.sort();
    ordered.append(remaining);
  }
  return ordered;
}

void LibraryManager::setErrorMessage(const QString &message) {
  if (m_errorMessage != message) {
    m_errorMessage = message;
    emit errorMessageChanged();
  }
}

void LibraryManager::clearErrorMessage() {
  if (!m_errorMessage.isEmpty()) {
    m_errorMessage.clear();
    emit errorMessageChanged();
  }
}

bool LibraryManager::trashSelected() {
  if (m_selectedPaths.isEmpty() || !m_settings) {
    return false;
  }

  const QString root = m_settings->saveDirectory();
  const QStringList paths = orderedSelectedPaths();
  int countSuccess = 0;
  QString lastTrashedName;
  QString lastError;

  for (const auto &path : paths) {
    QString err;
    if (m_trashManager.trashFile(path, root, &err)) {
      countSuccess++;
      lastTrashedName = QFileInfo(path).fileName();
      m_selectedPaths.remove(path);
      emit itemTrashed(path);
      emit itemDeleted(path);
    } else if (!err.isEmpty()) {
      lastError = err;
    }
  }

  if (countSuccess > 0) {
    if (m_lastTrashedFileName != lastTrashedName) {
      m_lastTrashedFileName = lastTrashedName;
      emit lastTrashedChanged();
    }
    emit selectionChanged();
    emit canUndoTrashChanged();
    if (lastError.isEmpty()) {
      clearErrorMessage();
    } else {
      setErrorMessage(lastError);
    }
    refresh();
    return true;
  }

  if (!lastError.isEmpty()) {
    setErrorMessage(lastError);
  }
  return false;
}

bool LibraryManager::permanentDeleteSelected() {
  if (m_selectedPaths.isEmpty() || !m_settings) {
    return false;
  }

  const QString root = m_settings->saveDirectory();
  const QStringList paths = orderedSelectedPaths();
  int countSuccess = 0;
  bool metaChanged = false;
  bool tagsPruned = false;
  QString lastError;

  for (const auto &path : paths) {
    QString err;
    if (m_trashManager.permanentDelete(path, root, &err)) {
      countSuccess++;
      m_selectedPaths.remove(path);
      emit itemDeleted(path);
      if (m_itemTags.remove(path) > 0) {
        metaChanged = true;
        tagsPruned = true;
      }
      if (m_favoritePaths.remove(path)) {
        metaChanged = true;
      }
    } else if (!err.isEmpty()) {
      lastError = err;
    }
  }

  if (metaChanged) {
    saveMetadata();
  }
  if (tagsPruned) {
    emit tagsChanged();
  }
  if (countSuccess > 0) {
    emit selectionChanged();
    if (lastError.isEmpty()) {
      clearErrorMessage();
    } else {
      setErrorMessage(lastError);
    }
    refresh();
    return true;
  }

  if (!lastError.isEmpty()) {
    setErrorMessage(lastError);
  }
  return false;
}

bool LibraryManager::copySelectedToClipboard() {
  const QStringList paths = orderedSelectedPaths();
  if (paths.isEmpty()) {
    return false;
  }

  const QString &firstPath = paths.constFirst();
  QImage img(firstPath);
  if (!img.isNull()) {
    QClipboard *clipboard = QGuiApplication::clipboard();
    clipboard->setImage(img);
    clearErrorMessage();
    emit operationCompleted(tr("Selected image copied to clipboard."));
    return true;
  }
  return false;
}

QVariantMap LibraryManager::compareSelectedImages() {
  QVariantMap res;
  const QStringList paths = orderedSelectedPaths();
  if (paths.size() < 2) {
    res["success"] = false;
    res["error"] = tr("Select at least 2 images to compare.");
    return res;
  }

  const QString &pathA = paths.at(0);
  const QString &pathB = paths.at(1);

  QImage imgA(pathA);
  QImage imgB(pathB);
  if (imgA.isNull() || imgB.isNull()) {
    res["success"] = false;
    res["error"] = tr("Failed to load one or both selected images.");
    return res;
  }

  DiffResult diff = ImageDiffEngine::compare(imgA, imgB);
  res["success"] = true;
  res["pathA"] = pathA;
  res["pathB"] = pathB;
  res["differentPixels"] = diff.differentPixels;
  res["similarityPercent"] = diff.similarityPercent;
  res["differencePercent"] = diff.differencePercent;
  res["dimensionsMatch"] = diff.dimensionsMatch;

  return res;
}

QVariantMap LibraryManager::batchConvertSelected(const QString &targetFormat,
                                                 int quality,
                                                 double scaleFactor,
                                                 const QString &targetDir,
                                                 const QString &renamePattern) {
  QVariantMap res;
  if (m_selectedPaths.isEmpty()) {
    res["success"] = false;
    res["error"] = "Hiçbir görsel seçilmedi.";
    return res;
  }

  QString outDir = targetDir.trimmed();
  if (outDir.isEmpty()) {
    if (!m_settings) {
      res["success"] = false;
      res["error"] = "Hedef dizin belirlenemedi.";
      return res;
    }
    outDir = m_settings->saveDirectory();
  }
  if (outDir.isEmpty()) {
    res["success"] = false;
    res["error"] = "Hedef dizin belirlenemedi.";
    return res;
  }
  QDir().mkpath(outDir);

  int successCount = 0;
  int idx = 1;
  const QStringList selectedOrdered = orderedSelectedPaths();
  for (const QString &srcPath : selectedOrdered) {
    QImage img(srcPath);
    if (img.isNull())
      continue;

    if (scaleFactor > 0.05 && std::abs(scaleFactor - 1.0) > 0.01) {
      int newW = std::max(1, static_cast<int>(img.width() * scaleFactor));
      int newH = std::max(1, static_cast<int>(img.height() * scaleFactor));
      img =
          img.scaled(newW, newH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    QFileInfo fi(srcPath);
    QString baseName = renamePattern.isEmpty() ? fi.completeBaseName()
                                               : renamePattern.arg(idx++);
    baseName = baseName.trimmed();
    baseName.replace(QLatin1Char('/'), QLatin1Char('_'));
    baseName.replace(QLatin1Char('\\'), QLatin1Char('_'));
    baseName.replace(QStringLiteral(".."), QStringLiteral("_"));
    baseName.remove(QLatin1Char('\0'));
    if (baseName.isEmpty() || baseName == QStringLiteral(".") ||
        baseName == QStringLiteral("..")) {
      baseName = fi.completeBaseName();
    }

    QString ext = targetFormat.trimmed().toLower();
    ext.remove(QLatin1Char('/'));
    ext.remove(QLatin1Char('\\'));
    ext.remove(QLatin1Char('.'));
    if (ext.isEmpty())
      ext = fi.suffix().toLower();
    if (ext.isEmpty())
      ext = QStringLiteral("png");

    QString destPath = QStringLiteral("%1/%2.%3").arg(outDir, baseName, ext);
    const QString srcAbsolute = fi.absoluteFilePath();
    if (QFileInfo(destPath).absoluteFilePath() == srcAbsolute) {
      destPath =
          QStringLiteral("%1/%2_converted.%3").arg(outDir, baseName, ext);
    }
    int collisionIdx = 1;
    while (QFileInfo::exists(destPath) && collisionIdx < 10000) {
      destPath = QStringLiteral("%1/%2_%3.%4")
                     .arg(outDir, baseName)
                     .arg(collisionIdx++)
                     .arg(ext);
    }

    if (img.save(destPath, ext.toLatin1().constData(), quality)) {
      successCount++;
    }
  }

  res["success"] = (successCount > 0);
  res["convertedCount"] = successCount;
  if (successCount > 0) {
    clearErrorMessage();
  }
  emit operationCompleted(
      QString("%1 görsel başarıyla dönüştürüldü.").arg(successCount));
  refresh();
  return res;
}

QVariantMap LibraryManager::findDuplicatesInLibrary(int tolerance) {
  QStringList allPaths;
  for (const auto &it : m_allItems) {
    allPaths.append(it.filePath);
  }

  QVector<DuplicateGroup> groups =
      DuplicateCleaner::findDuplicates(allPaths, tolerance);
  QVariantMap res;
  res["groupCount"] = groups.size();

  qint64 totalReclaim = 0;
  QVariantList groupList;
  for (const auto &g : groups) {
    QVariantMap gm;
    gm["primary"] = g.primaryFilePath;
    gm["duplicates"] = g.duplicateFilePaths;
    gm["reclaimableBytes"] = g.totalReclaimableBytes;
    gm["reclaimableFormatted"] = formatFileSize(g.totalReclaimableBytes);
    totalReclaim += g.totalReclaimableBytes;
    groupList.append(gm);
  }

  res["totalReclaimable"] = totalReclaim;
  res["totalReclaimableFormatted"] = formatFileSize(totalReclaim);
  res["groups"] = groupList;

  emit duplicateScanFinished(static_cast<int>(groups.size()), totalReclaim);
  return res;
}

qint64 LibraryManager::cleanDuplicatesInLibrary(int tolerance,
                                                bool moveToTrash) {
  if (!m_settings) {
    return 0;
  }

  QStringList allPaths;
  allPaths.reserve(m_allItems.size());
  for (const auto &it : m_allItems) {
    allPaths.append(it.filePath);
  }

  const QVector<DuplicateGroup> groups =
      DuplicateCleaner::findDuplicates(allPaths, tolerance);
  if (groups.isEmpty()) {
    clearErrorMessage();
    return 0;
  }

  const QString root = m_settings->saveDirectory();
  qint64 freedBytes = 0;
  int removedCount = 0;
  bool selectionChangedFlag = false;
  bool metaChanged = false;
  bool tagsPruned = false;
  QString lastTrashedName;
  QString lastError;

  for (const auto &group : groups) {
    const QString primaryCanonical =
        QFileInfo(group.primaryFilePath).canonicalFilePath();
    for (const QString &dup : group.duplicateFilePaths) {
      const QFileInfo fi(dup);
      const QString dupCanonical = fi.canonicalFilePath();
      if (dupCanonical.isEmpty() || dupCanonical == primaryCanonical ||
          !fi.exists()) {
        continue;
      }
      const qint64 sz = fi.size();
      QString err;
      const bool ok = moveToTrash
                          ? m_trashManager.trashFile(dup, root, &err)
                          : m_trashManager.permanentDelete(dup, root, &err);
      if (ok) {
        freedBytes += sz;
        removedCount++;
        if (moveToTrash) {
          lastTrashedName = fi.fileName();
          emit itemTrashed(dup);
        } else {
          if (m_itemTags.remove(dup) > 0) {
            metaChanged = true;
            tagsPruned = true;
          }
          if (m_favoritePaths.remove(dup)) {
            metaChanged = true;
          }
        }
        emit itemDeleted(dup);
        if (m_selectedPaths.remove(dup)) {
          selectionChangedFlag = true;
        }
      } else if (!err.isEmpty()) {
        lastError = err;
      }
    }
  }

  if (metaChanged) {
    saveMetadata();
  }
  if (tagsPruned) {
    emit tagsChanged();
  }
  if (selectionChangedFlag) {
    emit selectionChanged();
  }
  if (removedCount > 0) {
    if (moveToTrash) {
      if (m_lastTrashedFileName != lastTrashedName) {
        m_lastTrashedFileName = lastTrashedName;
        emit lastTrashedChanged();
      }
      emit canUndoTrashChanged();
    }
    if (lastError.isEmpty()) {
      clearErrorMessage();
    } else {
      setErrorMessage(lastError);
    }
    emit operationCompleted(tr("Removed %1 duplicate files (%2 freed).")
                                .arg(removedCount)
                                .arg(formatFileSize(freedBytes)));
    refresh();
  } else if (!lastError.isEmpty()) {
    setErrorMessage(lastError);
  }

  return freedBytes;
}

QVariantMap LibraryManager::sanitizeItemMetadata(int row) {
  QVariantMap result;
  result[QStringLiteral("success")] = false;

  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()) ||
      !m_settings) {
    result[QStringLiteral("error")] = tr("Invalid item selection.");
    setErrorMessage(result[QStringLiteral("error")].toString());
    return result;
  }

  const QString path = m_filteredItems.at(row).filePath;
  if (!m_trashManager.isPathSafe(path, m_settings->saveDirectory())) {
    result[QStringLiteral("error")] =
        tr("Security error: File is outside the screenshot library.");
    setErrorMessage(result[QStringLiteral("error")].toString());
    return result;
  }

  const qint64 originalBytes = QFileInfo(path).size();
  if (!MetadataSanitizer::sanitizeFile(path)) {
    result[QStringLiteral("error")] = tr("Failed to sanitize image metadata.");
    setErrorMessage(result[QStringLiteral("error")].toString());
    return result;
  }

  const qint64 sanitizedBytes = QFileInfo(path).size();
  clearErrorMessage();
  result[QStringLiteral("success")] = true;
  result[QStringLiteral("path")] = path;
  result[QStringLiteral("originalBytes")] = originalBytes;
  result[QStringLiteral("sanitizedBytes")] = sanitizedBytes;
  emit operationCompleted(tr("Image metadata sanitized."));
  refresh();
  return result;
}

bool LibraryManager::generatePdfReportFromSelected(const QString &outputPath,
                                                   const QString &title,
                                                   const QString &notes) {
  const QStringList paths = orderedSelectedPaths();
  if (paths.isEmpty())
    return false;

  QVector<PdfReportEntry> entries;
  entries.reserve(paths.size());
  for (const QString &p : paths) {
    PdfReportEntry e;
    e.imagePath = p;
    e.title = QFileInfo(p).fileName();
    e.tags = m_itemTags.value(p).join(", ");
    e.timestamp = QFileInfo(p).lastModified();
    entries.append(e);
  }

  PdfReportOptions opt;
  if (!title.isEmpty())
    opt.title = title;
  if (!notes.isEmpty())
    opt.notes = notes;

  bool ok = PdfReportGenerator::generateReport(outputPath, entries, opt);
  if (ok) {
    emit operationCompleted("PDF Raporu başarıyla oluşturuldu.");
  }
  return ok;
}

QVariantList LibraryManager::extractPaletteFromItem(int row, int maxColors) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return {};
  QImage img(m_filteredItems[row].filePath);
  if (img.isNull())
    return {};

  QVector<PaletteColor> colors = PaletteExtractor::extract(img, maxColors);
  QVariantList list;
  for (const auto &c : colors) {
    QVariantMap cm;
    cm["hex"] = c.hex;
    cm["rgb"] = c.rgb;
    cm["hsl"] = c.hsl;
    cm["tailwindClass"] = c.tailwindClass;
    cm["tailwindName"] = c.tailwindName;
    cm["dominancePercent"] = c.dominancePercent;
    list.append(cm);
  }
  return list;
}

QString LibraryManager::extractTableFromItem(int row, const QString &format) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return {};
  QImage img(m_filteredItems[row].filePath);
  if (img.isNull())
    return {};

  OcrEngine ocr;
  OcrResult ocrRes = ocr.recognize(img);
  ExtractedTable tbl = TableExtractor::extractFromOcr(ocrRes.blocks);
  if (!tbl.isValid) {
    tbl = TableExtractor::extractFromText(ocrRes.fullText);
  }

  if (format == "csv") {
    return TableExtractor::toCsv(tbl);
  } else if (format == "json") {
    return TableExtractor::toJson(tbl);
  }
  return TableExtractor::toMarkdown(tbl);
}

QString LibraryManager::exportWithMockupFrame(int row, int presetIndex,
                                              int padding,
                                              const QString &outputPath) {
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()))
    return {};
  QString src = m_filteredItems[row].filePath;
  QImage img(src);
  if (img.isNull())
    return {};

  MockupOptions opt;
  opt.preset = static_cast<MockupPreset>(std::clamp(presetIndex, 0, 6));
  opt.padding = padding;

  QImage framed = MockupFrameGenerator::generate(img, opt);
  if (framed.isNull())
    return {};

  QFileInfo fi(src);
  QString dest = outputPath.trimmed();
  if (dest.isEmpty()) {
    dest = fi.dir().filePath(fi.completeBaseName() +
                             QStringLiteral("_mockup.png"));
  }
  if (dest.isEmpty()) {
    setErrorMessage(tr("Invalid mockup export destination."));
    return {};
  }

  QDir().mkpath(QFileInfo(dest).absolutePath());
  QSaveFile out(dest);
  if (!out.open(QIODevice::WriteOnly)) {
    setErrorMessage(tr("Failed to open destination for mockup export."));
    return {};
  }
  if (!framed.save(&out, "PNG")) {
    out.cancelWriting();
    setErrorMessage(tr("Failed to encode mockup image."));
    return {};
  }
  if (!out.commit()) {
    setErrorMessage(tr("Failed to save mockup image."));
    return {};
  }

  clearErrorMessage();
  emit operationCompleted(tr("Mockup framed image saved."));
  refresh();
  return dest;
}

QVariantMap LibraryManager::renameItem(int row, const QString &newName) {
  QVariantMap result;
  if (row < 0 || row >= static_cast<int>(m_filteredItems.size()) ||
      !m_settings) {
    result["success"] = false;
    result["error"] = tr("Invalid item selection.");
    return result;
  }

  QString oldPath = m_filteredItems.at(row).filePath;
  QString root = m_settings->saveDirectory();
  result = m_trashManager.renameFile(oldPath, newName, root);

  if (result["success"].toBool()) {
    clearErrorMessage();
    QString newPath = result["newPath"].toString();
    if (m_selectedPaths.remove(oldPath)) {
      m_selectedPaths.insert(newPath);
    }
    if (m_itemTags.contains(oldPath)) {
      m_itemTags[newPath] = m_itemTags.take(oldPath);
    }
    if (m_favoritePaths.remove(oldPath)) {
      m_favoritePaths.insert(newPath);
    }
    saveMetadata();
    emit operationCompleted(tr("File renamed."));
    refresh();
  } else {
    setErrorMessage(result["error"].toString());
  }

  return result;
}

QVariantMap LibraryManager::exportAnnotatedImage(
    const QString &sourcePath, const QString &overlayDataUrl, qreal viewportX,
    qreal viewportY, qreal viewportWidth, qreal viewportHeight,
    const QSize &canvasSize, const QRectF &normalizedCrop) {
  QVariantMap result;
  result[QStringLiteral("success")] = false;

  if (!m_settings ||
      !m_trashManager.isPathSafe(sourcePath, m_settings->saveDirectory())) {
    result[QStringLiteral("error")] =
        tr("Security error: File is outside the screenshot library.");
    return result;
  }
  if (viewportWidth <= 0.0 || viewportHeight <= 0.0) {
    result[QStringLiteral("error")] = tr("Editor viewport is invalid.");
    return result;
  }

  const qsizetype comma = overlayDataUrl.indexOf(u',');
  if (comma < 0) {
    result[QStringLiteral("error")] = tr("Failed to decode annotation data.");
    return result;
  }
  const QImage source(sourcePath);
  const QImage overlay = QImage::fromData(
      QByteArray::fromBase64(overlayDataUrl.mid(comma + 1).toLatin1()), "PNG");
  if (source.isNull() || overlay.isNull()) {
    result[QStringLiteral("error")] =
        tr("Failed to load image or annotation data.");
    return result;
  }

  qreal scaleX = 1.0;
  qreal scaleY = 1.0;
  if (canvasSize.isValid() && canvasSize.width() > 0 &&
      canvasSize.height() > 0 && overlay.size() != canvasSize) {
    scaleX = static_cast<qreal>(overlay.width()) /
             static_cast<qreal>(canvasSize.width());
    scaleY = static_cast<qreal>(overlay.height()) /
             static_cast<qreal>(canvasSize.height());
  }

  const QRect viewport = QRectF(viewportX * scaleX, viewportY * scaleY,
                                viewportWidth * scaleX, viewportHeight * scaleY)
                             .toAlignedRect()
                             .intersected(overlay.rect());
  if (viewport.isEmpty()) {
    result[QStringLiteral("error")] =
        tr("Annotation area is outside the image bounds.");
    return result;
  }

  QImage composited =
      source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  const QImage annotations = overlay.copy(viewport).scaled(
      composited.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  QPainter painter(&composited);
  painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  painter.drawImage(QPoint(), annotations);
  painter.end();

  if (normalizedCrop.isValid() && !normalizedCrop.isEmpty() &&
      std::isfinite(normalizedCrop.x()) && std::isfinite(normalizedCrop.y()) &&
      std::isfinite(normalizedCrop.width()) &&
      std::isfinite(normalizedCrop.height())) {
    const QRectF clamped =
        normalizedCrop.intersected(QRectF(0.0, 0.0, 1.0, 1.0));
    if (clamped.isValid() && !clamped.isEmpty()) {
      const qreal imgW = static_cast<qreal>(composited.width());
      const qreal imgH = static_cast<qreal>(composited.height());
      const int cropX = static_cast<int>(std::round(clamped.x() * imgW));
      const int cropY = static_cast<int>(std::round(clamped.y() * imgH));
      const int cropW =
          std::max(1, static_cast<int>(std::round(clamped.width() * imgW)));
      const int cropH =
          std::max(1, static_cast<int>(std::round(clamped.height() * imgH)));
      const QRect pixelCrop =
          QRect(cropX, cropY, cropW, cropH).intersected(composited.rect());
      if (pixelCrop.isValid() && !pixelCrop.isEmpty()) {
        composited = composited.copy(pixelCrop);
      }
    }
  }

  const QFileInfo sourceInfo(sourcePath);
  const QString destination = sourceInfo.dir().filePath(
      QStringLiteral("%1_edited_%2.png")
          .arg(sourceInfo.completeBaseName(),
               QDateTime::currentDateTime().toString(
                   QStringLiteral("yyyyMMdd_HHmmss_zzz"))));
  QBuffer buffer;
  buffer.open(QIODevice::WriteOnly);
  if (!composited.save(&buffer, "PNG")) {
    result[QStringLiteral("error")] = tr("Failed to encode edited image.");
    return result;
  }
  QSaveFile output(destination);
  if (!output.open(QIODevice::WriteOnly) ||
      output.write(buffer.data()) != buffer.data().size() || !output.commit()) {
    result[QStringLiteral("error")] = tr("Failed to save edited image safely.");
    return result;
  }

  clearErrorMessage();
  result[QStringLiteral("success")] = true;
  result[QStringLiteral("path")] = destination;
  emit operationCompleted(tr("Edited image saved."));
  refresh();
  return result;
}

bool LibraryManager::clearThumbnailCache() {
  if (m_cache) {
    bool ok = m_cache->clearCache();
    emit thumbnailCacheCleared(ok);
    return ok;
  }
  return false;
}

bool LibraryManager::isPathInLibrary(const QString &path) const {
  if (!m_settings) {
    return false;
  }
  return m_trashManager.isPathSafe(path, m_settings->saveDirectory());
}

QString LibraryManager::formatFileSize(qint64 bytes) const {
  double dBytes = static_cast<double>(bytes);
  if (bytes < 1024) {
    return QString("%1 B").arg(bytes);
  } else if (bytes < 1024 * 1024) {
    return QString("%1 KB").arg(QString::number(dBytes / 1024.0, 'f', 1));
  } else if (bytes < 1024 * 1024 * 1024) {
    return QString("%1 MB").arg(
        QString::number(dBytes / (1024.0 * 1024.0), 'f', 1));
  } else {
    return QString("%1 GB").arg(
        QString::number(dBytes / (1024.0 * 1024.0 * 1024.0), 'f', 2));
  }
}

} // namespace ro_screenshot
