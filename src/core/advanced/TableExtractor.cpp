#include "TableExtractor.hpp"
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <algorithm>
#include <cstdlib>

namespace ro_screenshot {

namespace {

QStringList parseCsvLine(const QString &line) {
  QStringList fields;
  QString current;
  bool inQuotes = false;

  for (qsizetype i = 0; i < line.size(); ++i) {
    const QChar ch = line[i];
    if (inQuotes) {
      if (ch == QLatin1Char('"')) {
        if (i + 1 < line.size() && line[i + 1] == QLatin1Char('"')) {
          current.append(QLatin1Char('"'));
          ++i;
        } else {
          inQuotes = false;
        }
      } else {
        current.append(ch);
      }
    } else {
      if (ch == QLatin1Char('"') && current.trimmed().isEmpty()) {
        current.clear();
        inQuotes = true;
      } else if (ch == QLatin1Char(',')) {
        fields.append(current);
        current.clear();
      } else {
        current.append(ch);
      }
    }
  }
  fields.append(current);
  return fields;
}

bool isMarkdownSeparatorRow(const QStringList &cells) {
  if (cells.isEmpty())
    return false;
  static const QRegularExpression sepCellRegex(
      QStringLiteral(R"(^:?-{3,}:?$)"));
  for (const QString &cell : cells) {
    if (!sepCellRegex.match(cell).hasMatch()) {
      return false;
    }
  }
  return true;
}

QString escapeMarkdownCell(QString cell) {
  cell.replace(QLatin1String("|"), QLatin1String("\\|"));
  cell.replace(QLatin1String("\r\n"), QLatin1String("<br>"));
  cell.replace(QLatin1Char('\n'), QLatin1String("<br>"));
  cell.replace(QLatin1Char('\r'), QLatin1String("<br>"));
  return cell;
}

} // namespace

TableExtractor::TableExtractor(QObject *parent) : QObject(parent) {}

ExtractedTable
TableExtractor::extractFromOcr(const QVector<OcrTextBlock> &blocks,
                               int yThreshold) {
  ExtractedTable table;
  if (blocks.isEmpty())
    return table;

  const int clampedThreshold = std::max(0, yThreshold);

  // Sort blocks strictly top-to-bottom, then left-to-right (strict weak
  // ordering)
  QVector<OcrTextBlock> sortedBlocks = blocks;
  std::sort(sortedBlocks.begin(), sortedBlocks.end(),
            [](const OcrTextBlock &a, const OcrTextBlock &b) {
              if (a.boundingBox.center().y() != b.boundingBox.center().y()) {
                return a.boundingBox.center().y() < b.boundingBox.center().y();
              }
              return a.boundingBox.x() < b.boundingBox.x();
            });

  // Group into rows based on Y proximity
  struct RowGroup {
    int avgY{0};
    QVector<OcrTextBlock> cells;
  };
  QVector<RowGroup> rowGroups;

  for (const auto &b : sortedBlocks) {
    bool foundRow = false;
    for (auto &rg : rowGroups) {
      if (std::abs(b.boundingBox.center().y() - rg.avgY) <= clampedThreshold) {
        rg.cells.append(b);
        rg.avgY = (rg.avgY + b.boundingBox.center().y()) / 2;
        foundRow = true;
        break;
      }
    }
    if (!foundRow) {
      RowGroup newRg;
      newRg.avgY = b.boundingBox.center().y();
      newRg.cells.append(b);
      rowGroups.append(newRg);
    }
  }

  int maxCols = 0;
  for (auto &rg : rowGroups) {
    std::sort(rg.cells.begin(), rg.cells.end(),
              [](const OcrTextBlock &a, const OcrTextBlock &b) {
                return a.boundingBox.x() < b.boundingBox.x();
              });
    QStringList rowData;
    for (const auto &c : rg.cells) {
      rowData.append(c.text.trimmed());
    }
    maxCols = std::max(maxCols, static_cast<int>(rowData.size()));
    table.rows.append(rowData);
  }

  table.columnCount = maxCols;
  table.rowCount = static_cast<int>(table.rows.size());
  table.isValid = (table.rowCount > 0 && table.columnCount > 0);
  return table;
}

ExtractedTable TableExtractor::extractFromText(const QString &rawText) {
  ExtractedTable table;
  static const QRegularExpression lineBreakRegex(QStringLiteral(R"(\r?\n)"));
  static const QRegularExpression multiSpaceRegex(QStringLiteral(R"(\s{2,})"));
  const QStringList lines = rawText.split(lineBreakRegex, Qt::SkipEmptyParts);
  int maxCols = 0;

  for (const QString &line : lines) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty())
      continue;

    QStringList cols;
    bool isPipeRow = false;
    if (trimmed.contains(QLatin1Char('\t'))) {
      cols = trimmed.split(QLatin1Char('\t'));
    } else if (trimmed.contains(QLatin1Char('|'))) {
      isPipeRow = true;
      QString stripped = trimmed;
      if (stripped.startsWith(QLatin1Char('|')))
        stripped.remove(0, 1);
      if (stripped.endsWith(QLatin1Char('|')))
        stripped.chop(1);
      cols = stripped.split(QLatin1Char('|'));
    } else if (trimmed.contains(QLatin1Char(','))) {
      cols = parseCsvLine(trimmed);
    } else {
      cols = trimmed.split(multiSpaceRegex);
    }

    QStringList cleanCols;
    cleanCols.reserve(cols.size());
    for (const auto &c : cols) {
      cleanCols.append(c.trimmed());
    }
    if (isPipeRow && isMarkdownSeparatorRow(cleanCols)) {
      continue;
    }
    if (!cleanCols.isEmpty()) {
      maxCols = std::max(maxCols, static_cast<int>(cleanCols.size()));
      table.rows.append(cleanCols);
    }
  }

  table.columnCount = maxCols;
  table.rowCount = static_cast<int>(table.rows.size());
  table.isValid = (table.rowCount > 0 && table.columnCount > 0);
  return table;
}

QString TableExtractor::toMarkdown(const ExtractedTable &table) {
  if (!table.isValid || table.rows.isEmpty())
    return {};

  QString md;
  // Header row
  const QStringList &header = table.rows.first();
  md += QLatin1Char('|');
  for (int i = 0; i < table.columnCount; ++i) {
    const QString cell =
        (i < header.size()) ? header[i] : QStringLiteral("Col %1").arg(i + 1);
    md += QLatin1Char(' ') + escapeMarkdownCell(cell) + QLatin1String(" |");
  }
  md += QLatin1String("\n|");
  for (int i = 0; i < table.columnCount; ++i) {
    md += QLatin1String(" --- |");
  }
  md += QLatin1Char('\n');

  // Data rows
  for (qsizetype r = 1; r < table.rows.size(); ++r) {
    const QStringList &row = table.rows[r];
    md += QLatin1Char('|');
    for (int c = 0; c < table.columnCount; ++c) {
      const QString cell = (c < row.size()) ? row[c] : QString();
      md += QLatin1Char(' ') + escapeMarkdownCell(cell) + QLatin1String(" |");
    }
    md += QLatin1Char('\n');
  }
  return md;
}

QString TableExtractor::toCsv(const ExtractedTable &table) {
  if (!table.isValid)
    return {};
  QString csv;
  for (const auto &row : table.rows) {
    QStringList escapedRow;
    escapedRow.reserve(row.size());
    for (const auto &cell : row) {
      if (cell.contains(QLatin1Char(',')) || cell.contains(QLatin1Char('"')) ||
          cell.contains(QLatin1Char('\n')) ||
          cell.contains(QLatin1Char('\r'))) {
        QString escaped = cell;
        escaped.replace(QLatin1Char('"'), QLatin1String("\"\""));
        escapedRow.append(QStringLiteral("\"%1\"").arg(escaped));
      } else {
        escapedRow.append(cell);
      }
    }
    csv += escapedRow.join(QLatin1Char(',')) + QLatin1Char('\n');
  }
  return csv;
}

QString TableExtractor::toJson(const ExtractedTable &table) {
  if (!table.isValid || table.rows.isEmpty())
    return QStringLiteral("[]");

  QJsonArray jsonArray;

  // Keep 1-row tables instead of dropping the only row
  if (table.rows.size() == 1) {
    const QStringList &row = table.rows.first();
    QJsonObject rowObj;
    for (int c = 0; c < table.columnCount; ++c) {
      rowObj[QStringLiteral("column_%1").arg(c + 1)] =
          (c < row.size()) ? row[c] : QString();
    }
    jsonArray.append(rowObj);
    return QString::fromUtf8(
        QJsonDocument(jsonArray).toJson(QJsonDocument::Indented));
  }

  // Deduplicate header keys
  const QStringList &header = table.rows.first();
  QStringList keys;
  keys.reserve(table.columnCount);
  QHash<QString, int> usedKeys;
  for (int c = 0; c < table.columnCount; ++c) {
    const QString baseKey = (c < header.size() && !header[c].isEmpty())
                                ? header[c]
                                : QStringLiteral("column_%1").arg(c + 1);
    QString uniqueKey = baseKey;
    int suffix = usedKeys.value(baseKey, 0);
    if (suffix > 0) {
      do {
        ++suffix;
        uniqueKey = QStringLiteral("%1_%2").arg(baseKey).arg(suffix);
      } while (usedKeys.contains(uniqueKey));
      usedKeys[baseKey] = suffix;
    } else {
      usedKeys[baseKey] = 1;
    }
    usedKeys.insert(uniqueKey, 1);
    keys.append(uniqueKey);
  }

  for (qsizetype r = 1; r < table.rows.size(); ++r) {
    const QStringList &row = table.rows[r];
    QJsonObject rowObj;
    for (int c = 0; c < table.columnCount; ++c) {
      const QString val = (c < row.size()) ? row[c] : QString();
      rowObj[keys[c]] = val;
    }
    jsonArray.append(rowObj);
  }
  return QString::fromUtf8(
      QJsonDocument(jsonArray).toJson(QJsonDocument::Indented));
}

} // namespace ro_screenshot
