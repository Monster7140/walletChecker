#include "FindingsModel.h"

#include <QFileInfo>

FindingsModel::FindingsModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int FindingsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visible.size();
}

QVariant FindingsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visible.size())
        return QVariant();
    const int src = m_visible.at(index.row());
    const Finding &f = m_all.at(src);
    switch (role) {
    case RuleIdRole: return f.ruleId;
    case Qt::DisplayRole:
    case TitleRole: return f.title;
    case SeverityRole: return f.severity;
    case SeverityLabelRole: return Severity::toString(f.severity);
    case SeverityColorRole: return Severity::color(f.severity);
    case CategoryRole: return f.category;
    case MasvsRole: return f.masvs;
    case CweRole: return f.cwe;
    case ConfidenceRole: return f.confidence;
    case FilePathRole: return f.filePath;
    case RelPathRole: return f.relPath;
    case FileNameRole: return QFileInfo(f.relPath).fileName();
    case LineRole: return f.line;
    case ColumnRole: return f.column;
    case SnippetRole: return f.snippet.trimmed();
    case DescriptionRole: return f.description;
    case RecommendationRole: return f.recommendation;
    case FixCodeRole: return f.fixCode;
    case FixedLineRole: return f.fixedLine;
    case LanguageRole: return f.language;
    case SuppressedRole: return f.suppressed;
    case SourceIndexRole: return src;
    case AiVerdictRole: return f.aiVerdict;
    default: return QVariant();
    }
}

QHash<int, QByteArray> FindingsModel::roleNames() const
{
    QHash<int, QByteArray> r;
    r[RuleIdRole] = "ruleId";
    r[TitleRole] = "title";
    r[SeverityRole] = "severity";
    r[SeverityLabelRole] = "severityLabel";
    r[SeverityColorRole] = "severityColor";
    r[CategoryRole] = "category";
    r[MasvsRole] = "masvs";
    r[CweRole] = "cwe";
    r[ConfidenceRole] = "confidence";
    r[FilePathRole] = "filePath";
    r[RelPathRole] = "relPath";
    r[FileNameRole] = "fileName";
    r[LineRole] = "line";
    r[ColumnRole] = "column";
    r[SnippetRole] = "snippet";
    r[DescriptionRole] = "description";
    r[RecommendationRole] = "recommendation";
    r[FixCodeRole] = "fixCode";
    r[FixedLineRole] = "fixedLine";
    r[LanguageRole] = "language";
    r[SuppressedRole] = "suppressed";
    r[SourceIndexRole] = "sourceIndex";
    r[AiVerdictRole] = "aiVerdict";
    return r;
}

void FindingsModel::setFindings(const FindingList &findings)
{
    beginResetModel();
    m_all = findings;
    m_visible.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (accepts(m_all.at(i)))
            m_visible << i;
    endResetModel();
    emit countChanged();
}

void FindingsModel::clear()
{
    setFindings(FindingList());
}

FindingList FindingsModel::visibleFindings(bool includeSuppressed) const
{
    FindingList out;
    for (int i = 0; i < m_all.size(); ++i)
        if (includeSuppressed || !m_all.at(i).suppressed)
            out << m_all.at(i);
    return out;
}

int FindingsModel::totalCount() const
{
    int n = 0;
    for (int i = 0; i < m_all.size(); ++i)
        if (!m_all.at(i).suppressed)
            ++n;
    return n;
}

bool FindingsModel::accepts(const Finding &f) const
{
    if (f.suppressed && !m_showSuppressed)
        return false;
    if (!(m_severityMask & (1 << f.severity)))
        return false;
    if (!m_category.isEmpty() && f.category != m_category)
        return false;
    if (!m_search.isEmpty()) {
        const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
        if (!f.title.contains(m_search, cs) && !f.relPath.contains(m_search, cs)
            && !f.ruleId.contains(m_search, cs) && !f.snippet.contains(m_search, cs)
            && !f.masvs.contains(m_search, cs) && !f.cwe.contains(m_search, cs))
            return false;
    }
    return true;
}

void FindingsModel::rebuild()
{
    beginResetModel();
    m_visible.clear();
    for (int i = 0; i < m_all.size(); ++i)
        if (accepts(m_all.at(i)))
            m_visible << i;
    endResetModel();
    emit countChanged();
}

void FindingsModel::setSeverityMask(int m)
{
    if (m == m_severityMask)
        return;
    m_severityMask = m;
    rebuild();
    emit filterChanged();
}

void FindingsModel::toggleSeverity(int severity)
{
    setSeverityMask(m_severityMask ^ (1 << severity));
}

void FindingsModel::setCategory(const QString &c)
{
    if (c == m_category)
        return;
    m_category = c;
    rebuild();
    emit filterChanged();
}

void FindingsModel::setSearchText(const QString &s)
{
    if (s == m_search)
        return;
    m_search = s;
    rebuild();
    emit filterChanged();
}

void FindingsModel::setShowSuppressed(bool s)
{
    if (s == m_showSuppressed)
        return;
    m_showSuppressed = s;
    rebuild();
    emit filterChanged();
}

QVariantList FindingsModel::severityCounts() const
{
    QVector<int> c(Severity::Count, 0);
    for (int i = 0; i < m_all.size(); ++i)
        if (!m_all.at(i).suppressed)
            c[m_all.at(i).severity]++;
    QVariantList l;
    for (int i = 0; i < c.size(); ++i)
        l << c.at(i);
    return l;
}

int FindingsModel::securityCount() const
{
    int n = 0;
    for (int i = 0; i < m_all.size(); ++i)
        if (!m_all.at(i).suppressed && m_all.at(i).category == QLatin1String("Security"))
            ++n;
    return n;
}

int FindingsModel::qualityCount() const
{
    int n = 0;
    for (int i = 0; i < m_all.size(); ++i)
        if (!m_all.at(i).suppressed && m_all.at(i).category == QLatin1String("Quality"))
            ++n;
    return n;
}

QVariantMap FindingsModel::get(int row) const
{
    if (row < 0 || row >= m_visible.size())
        return QVariantMap();
    QVariantMap m = m_all.at(m_visible.at(row)).toMap();
    m.insert(QStringLiteral("sourceIndex"), m_visible.at(row));
    m.insert(QStringLiteral("severityColor"), Severity::color(m_all.at(m_visible.at(row)).severity));
    return m;
}

void FindingsModel::setSuppressed(int row, bool suppressed)
{
    if (row < 0 || row >= m_visible.size())
        return;
    m_all[m_visible.at(row)].suppressed = suppressed;
    if (!m_showSuppressed && suppressed) {
        rebuild();
    } else {
        const QModelIndex idx = index(row);
        emit dataChanged(idx, idx);
        emit countChanged();
    }
}

int FindingsModel::rowForSourceIndex(int sourceIndex) const
{
    return m_visible.indexOf(sourceIndex);
}

QSet<QString> FindingsModel::suppressedKeys() const
{
    QSet<QString> keys;
    for (int i = 0; i < m_all.size(); ++i)
        if (m_all.at(i).suppressed)
            keys.insert(m_all.at(i).key());
    return keys;
}

void FindingsModel::applySuppressedKeys(const QSet<QString> &keys)
{
    for (int i = 0; i < m_all.size(); ++i)
        m_all[i].suppressed = keys.contains(m_all.at(i).key());
    rebuild();
}

void FindingsModel::setAiVerdict(int sourceIndex, const QString &verdict)
{
    if (sourceIndex < 0 || sourceIndex >= m_all.size())
        return;
    m_all[sourceIndex].aiVerdict = verdict;
    const int row = m_visible.indexOf(sourceIndex);
    if (row >= 0) {
        const QModelIndex idx = index(row);
        emit dataChanged(idx, idx);
    }
}
