#ifndef FINDINGSMODEL_H
#define FINDINGSMODEL_H

#include "Finding.h"

#include <QAbstractListModel>
#include <QSet>

// List model of findings with severity / category / text filtering for the QML views.
class FindingsModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countChanged)
    Q_PROPERTY(int severityMask READ severityMask WRITE setSeverityMask NOTIFY filterChanged)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY filterChanged)
    Q_PROPERTY(bool showSuppressed READ showSuppressed WRITE setShowSuppressed NOTIFY filterChanged)
    Q_PROPERTY(QVariantList severityCounts READ severityCounts NOTIFY countChanged)
    Q_PROPERTY(int securityCount READ securityCount NOTIFY countChanged)
    Q_PROPERTY(int qualityCount READ qualityCount NOTIFY countChanged)

public:
    enum Roles {
        RuleIdRole = Qt::UserRole + 1, TitleRole, SeverityRole, SeverityLabelRole, SeverityColorRole,
        CategoryRole, MasvsRole, CweRole, ConfidenceRole, FilePathRole, RelPathRole, FileNameRole,
        LineRole, ColumnRole, SnippetRole, DescriptionRole, RecommendationRole, FixCodeRole,
        FixedLineRole, LanguageRole, SuppressedRole, SourceIndexRole, AiVerdictRole
    };

    explicit FindingsModel(QObject *parent = 0);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setFindings(const FindingList &findings);
    const FindingList &allFindings() const { return m_all; }
    FindingList visibleFindings(bool includeSuppressed) const;

    int count() const { return m_visible.size(); }
    int totalCount() const;
    int severityMask() const { return m_severityMask; }
    void setSeverityMask(int m);
    QString category() const { return m_category; }
    void setCategory(const QString &c);
    QString searchText() const { return m_search; }
    void setSearchText(const QString &s);
    bool showSuppressed() const { return m_showSuppressed; }
    void setShowSuppressed(bool s);
    QVariantList severityCounts() const;
    int securityCount() const;
    int qualityCount() const;

    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE void toggleSeverity(int severity);
    Q_INVOKABLE void setSuppressed(int row, bool suppressed);
    Q_INVOKABLE int rowForSourceIndex(int sourceIndex) const;
    Q_INVOKABLE void clear();
    void setAiVerdict(int sourceIndex, const QString &verdict);

    QSet<QString> suppressedKeys() const;
    void applySuppressedKeys(const QSet<QString> &keys);

signals:
    void countChanged();
    void filterChanged();

private:
    void rebuild();
    bool accepts(const Finding &f) const;

    FindingList m_all;
    QVector<int> m_visible;
    int m_severityMask = 0x1F;
    QString m_category;
    QString m_search;
    bool m_showSuppressed = false;
};

#endif // FINDINGSMODEL_H
