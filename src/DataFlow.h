#ifndef DATAFLOW_H
#define DATAFLOW_H

#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

// Lightweight intra-file data-flow analysis for Java and Kotlin sources.
//
// The analyzer does not build a full AST. It removes comments, splits the file into statements,
// tracks method and class scopes by brace structure, and records every assignment, declaration,
// method parameter and same-file call. From that it computes, per variable:
//   * taint kinds (e.g. "untrusted" input from intents/deep links, "sensitive" user secrets),
//     propagated through assignments, receiver mutation (sb.append(x), intent.putExtra(k, x))
//     and same-file method calls (argument -> parameter binding);
//   * constant-ness: whether every value a variable can hold is a literal embedded in the app
//     (string/byte-array literals, R.string resources, BuildConfig fields, zero-filled arrays).
// Rules then ask whether an argument of a sink call (rawQuery, loadUrl, SecretKeySpec, ...)
// carries a given kind, and receive a human readable source -> sink trace.

struct FlowKind
{
    QString name;
    QRegularExpression sources;      // matched against expression text (strings kept)
    QRegularExpression sanitizers;   // an expression matching this drops the kind
    bool receiverPropagation = true; // x.append(tainted) taints x
    bool nameBased = false;          // variables named like secrets carry this kind
};

struct FlowParamSource
{
    QRegularExpression signature;    // matched against the method header (annotations included)
    QRegularExpression paramType;    // exact type match, e.g. ^(?:Intent)$ ; empty = any
    QRegularExpression fileRequires; // file must match, e.g. extends ContentProvider
    QString kind;
};

struct FlowConfig
{
    QVector<FlowKind> kinds;
    QVector<FlowParamSource> paramSources;
    bool isEmpty() const { return kinds.isEmpty(); }
    int kindIndex(const QString &name) const;
};

struct FlowSink
{
    QRegularExpression call;   // must end at the opening parenthesis of the call
    QList<int> args;           // argument indexes to inspect; empty = all
    int maxArgs = -1;          // skip calls with more arguments (e.g. sendBroadcast(intent, permission))
    quint32 kindMask = 0;      // bit i = FlowConfig::kinds[i]
    bool constant = false;     // report when the argument is an embedded constant
};

// Taint that arrives at a method parameter from a call in another file (cross-file summaries).
struct ParamTaint
{
    int arg = 0;
    quint32 kinds = 0;
    QMap<int, QString> trace;   // kind index -> trace
};
typedef QHash<QString, QVector<ParamTaint> > ExternalTaints;   // key: "methodName/arity"

struct FlowSummary
{
    QStringList declared;       // "methodName/arity" declared in the file
    ExternalTaints outgoing;    // tainted arguments passed to methods not declared in the file
};

struct FlowHit
{
    int line = 0;              // 1-based
    int column = 0;            // 1-based
    QString trace;
};

class DataFlowModel
{
public:
    DataFlowModel(const FlowConfig &config, const QString &content, bool kotlin,
                  const ExternalTaints *external = 0);

    FlowSummary summary(const QString &fileTag) const;

    QVector<FlowHit> findSinks(const FlowSink &sink) const;

    // Exposed for tests/diagnostics.
    int statementCount() const { return m_stmts.size(); }

private:
    struct Stmt { int begin; int end; int line; int method; };
    struct Method { QString name; QStringList params; QStringList types; int parent; QString header; };
    struct Def { int stmt; QString code; QString bare; int method; bool receiver; bool literalOnly; };
    struct Taint { quint32 kinds = 0; QMap<int, QString> trace; };

    const FlowConfig &m_cfg;
    bool m_kotlin;
    const ExternalTaints *m_external;
    QString m_code;   // comments blanked
    QString m_bare;   // comments and string contents blanked (Kotlin templates kept)
    QVector<int> m_lineStarts;
    QVector<Stmt> m_stmts;
    QVector<Method> m_methods;
    QVector<QSet<QString> > m_locals;       // per method: declared locals and params
    QHash<QString, QVector<Def> > m_defs;   // var key -> definitions
    QSet<QString> m_filled;                 // arrays filled at runtime (nextBytes, read, ...)
    QHash<QString, Taint> m_taint;
    mutable QHash<QString, int> m_constState;     // 0 = visiting, 1 = const, 2 = not const
    mutable QHash<QString, QString> m_constTrace;

    void sanitize(const QString &src);
    void split();
    void collect();
    void propagate();

    int lineOf(int offset) const;
    QString keyFor(const QString &name, int method) const;
    QString nameOfKey(const QString &key) const;
    void addDef(const QString &key, int stmt, int begin, int end, int method, bool receiver);
    Taint evalTaint(const QString &code, const QString &bare, int method, int line) const;
    bool isConstExpr(const QString &code, int method, QString *trace, int depth) const;
    bool isConstKey(const QString &key, QString *trace, int depth) const;
    QVector<QPair<int, int> > callArgs(int openParen, int limit) const;
    bool isSensitiveName(const QString &name) const;
};

#endif // DATAFLOW_H
