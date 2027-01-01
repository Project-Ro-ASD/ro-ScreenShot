#pragma once

#include <QImage>
#include <QObject>
#include <QString>

namespace ro_screenshot {

struct AiResponse {
  Q_GADGET
  Q_PROPERTY(bool success MEMBER success)
  Q_PROPERTY(QString text MEMBER text)
  Q_PROPERTY(QString codeSnippet MEMBER codeSnippet)
  Q_PROPERTY(QString errorMessage MEMBER errorMessage)

public:
  bool success{false};
  QString text;
  QString codeSnippet;
  QString errorMessage;
};

class AiAssistantEngine : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool isBusy READ isBusy NOTIFY busyChanged)
  Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY apiKeyChanged)
  Q_PROPERTY(
      QString endpoint READ endpoint WRITE setEndpoint NOTIFY endpointChanged)

public:
  enum class AiTaskType {
    ExplainError,
    ExtractCode,
    SummarizeText,
    TranslateContent
  };
  Q_ENUM(AiTaskType)

  explicit AiAssistantEngine(QObject *parent = nullptr);
  ~AiAssistantEngine() override = default;

  bool isBusy() const;
  QString apiKey() const;
  void setApiKey(const QString &key);

  QString endpoint() const;
  void setEndpoint(const QString &ep);

  Q_INVOKABLE void analyzeText(const QString &text, AiTaskType task);
  Q_INVOKABLE void analyzeImage(const QImage &image, AiTaskType task);

  // Synchronous heuristic local analyzer (offline fallback)
  static AiResponse analyzeOffline(const QString &text, AiTaskType task);

signals:
  void busyChanged(bool busy);
  void apiKeyChanged();
  void endpointChanged();
  void analysisReady(const AiResponse &response);
  void analysisFailed(const QString &errorMessage);

private:
  bool m_isBusy{false};
  QString m_apiKey;
  QString m_endpoint{"https://generativelanguage.googleapis.com/v1beta/models/"
                     "gemini-pro:generateContent"};
};

using AiTaskType = AiAssistantEngine::AiTaskType;

} // namespace ro_screenshot
