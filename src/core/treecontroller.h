#pragma once

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>
#include <utility>

class TreeController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList trees READ trees NOTIFY treesChanged)
    Q_PROPERTY(QVariantList nodes READ nodes NOTIFY frameChanged)
    Q_PROPERTY(QVariantList edges READ edges NOTIFY frameChanged)
    Q_PROPERTY(QString message READ message NOTIFY frameChanged)
    Q_PROPERTY(QString frameLabel READ frameLabel NOTIFY frameChanged)
    Q_PROPERTY(QString operation READ operation NOTIFY frameChanged)
    Q_PROPERTY(QString splitPivot READ splitPivot NOTIFY frameChanged)
    Q_PROPERTY(int operationPrimaryTreeId READ operationPrimaryTreeId NOTIFY operationTreesChanged)
    Q_PROPERTY(
        int operationSecondaryTreeId READ operationSecondaryTreeId NOTIFY operationTreesChanged)
    Q_PROPERTY(int frameDuration READ frameDuration NOTIFY frameChanged)
    Q_PROPERTY(int frameDelay READ frameDelay NOTIFY frameChanged)
    Q_PROPERTY(int step READ step NOTIFY frameChanged)
    Q_PROPERTY(int stepCount READ stepCount NOTIFY frameChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)

   public:
    explicit TreeController(QObject* parent = nullptr);

    QVariantList trees() const { return m_trees; }
    QVariantList nodes() const { return m_nodes; }
    QVariantList edges() const { return m_edges; }
    QString message() const { return m_message; }
    QString frameLabel() const;
    QString operation() const { return m_operation; }
    QString splitPivot() const { return m_splitPivot; }
    int operationPrimaryTreeId() const { return m_operationPrimaryTreeId; }
    int operationSecondaryTreeId() const { return m_operationSecondaryTreeId; }
    int frameDuration() const;
    int frameDelay() const;
    int step() const { return m_step; }
    int stepCount() const { return m_frames.size(); }
    bool playing() const { return m_playing; }
    double speed() const { return m_speed; }

    void setSpeed(double value);

    Q_INVOKABLE void createTree(const QString& type, int degree = 2);
    Q_INVOKABLE void deleteTree(int id);
    Q_INVOKABLE void add(int id, const QString& key);
    Q_INVOKABLE void remove(int id, const QString& key);
    Q_INVOKABLE void split(int id, const QString& key);
    Q_INVOKABLE void merge(int leftId, int rightId);
    Q_INVOKABLE void splay(int id, const QString& key);
    Q_INVOKABLE void rotate(int id, const QString& key, const QString& direction);
    Q_INVOKABLE void balance(int id);
    Q_INVOKABLE void insertRandom(int id, int count, const QString& minimum = "0",
                                  const QString& maximum = "999999999999");
    Q_INVOKABLE void demoRotation(const QString& kind);
    Q_INVOKABLE void convert(int id, const QString& type, int degree = 2);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void finish();

   signals:
    void treesChanged();
    void frameChanged();
    void playingChanged();
    void speedChanged();
    void operationTreesChanged();

   private slots:
    void tick();

   private:
    struct NodeState {
        int id = -1;
        QString key;
        int parent = -1;
        int left = -1;
        int right = -1;
        int priority = 0;
        QString color = "#7e9cd4";
    };

    struct Page {
        QStringList keys;
        QVector<int> children;
    };
    using PageStep = std::function<void(int, const QString&)>;

    struct TreeState {
        int id = 0;
        QString type;
        int degree = 2;
        QPointF position;
        int root = -1;
        QHash<int, NodeState> nodes;
        QHash<int, Page> pages;
    };

    struct SnapshotOptions {
        QSet<int> searching;
        QSet<int> moving;
        QSet<int> appearing;
        QSet<int> removing;
        QHash<int, QString> colors;
        QHash<int, qreal> opacity;
        QHash<int, qreal> scale;
        QHash<int, QPointF> positions;
        QString operation;
        QString phase;
        QString pivot;
        bool hideEdges = false;
        int duration = 980;
        int delay = 0;
    };

    struct AnimationFrame {
        QVariantMap data;
        QString signature;
    };

    QVariantList m_trees;
    QVariantList m_nodes;
    QVariantList m_edges;
    QVector<TreeState> m_treeStates;
    QVector<AnimationFrame> m_frames;
    QTimer m_timer;
    QString m_message;
    QString m_operation;
    QString m_splitPivot;
    int m_operationPrimaryTreeId = 0;
    int m_operationSecondaryTreeId = 0;
    int m_step = 0;
    bool m_playing = false;
    double m_speed = 1.0;
    int m_nextTreeId = 1;
    int m_nextNodeId = 1;
    int m_frameDelay = 980;

    static bool isValidTreeType(const QString& type);
    int treeIndex(int id) const;
    TreeState* treeForId(int id);
    const TreeState* treeForId(int id) const;
    void refreshTreesVariant();
    void rebuild();
    void setMessage(const QString& message);
    void settleCurrentAnimation();

    QVariantMap snapshot(const QVector<TreeState>& trees) const;
    QVariantMap snapshot(const QVector<TreeState>& trees, const SnapshotOptions& options) const;
    QString snapshotSignature(const QVariantMap& frame) const;
    void appendFrame(QVector<AnimationFrame>& frames, const QVariantMap& frame) const;
    void beginAnimation(const QVector<QVariantMap>& frames, const QString& message,
                        int intervalMs = 980, bool autoplay = true);
    QVariantMap stableSnapshot(const QVector<TreeState>& trees,
                               const QString& operation = QString(),
                               const QString& pivot = QString()) const;

    static QVector<QString> keysOf(const TreeState& tree);
    static QVariantList keysVariant(const TreeState& tree);
    static int compareKeys(const QString& left, const QString& right);
    static QString normalizeKey(QString key);
    static int height(const TreeState& tree, int nodeId);
    static int balanceFactor(const TreeState& tree, int nodeId);
    static int subtreeMinimum(const TreeState& tree, int nodeId);
    static int subtreeMaximum(const TreeState& tree, int nodeId);
    static void collectInOrder(const TreeState& tree, int nodeId, QVector<int>& result);
    static void collectReachable(const TreeState& tree, int nodeId, QSet<int>& result);
    static void setParentLink(TreeState& tree, int parentId, int oldChildId, int newChildId);
    static int rotateLeft(TreeState& tree, int pivotId);
    static int rotateRight(TreeState& tree, int pivotId);
    static bool isRed(const TreeState& tree, int nodeId);
    static bool rbInvariantValid(const TreeState& tree);
    static void fixRbInsert(TreeState& tree, int nodeId);
    static void rebuildRb(TreeState& tree);
    static int insertExistingNode(TreeState& tree, NodeState node);
    int insertNode(TreeState& tree, const QString& key);
    int insertAvlBalanced(TreeState& tree, const QString& key);
    static void restoreTreapHeap(TreeState& tree, int nodeId);
    static bool removeNode(TreeState& tree, int nodeId);
    static int mergeRoots(TreeState& tree, int left, int right);
    static std::pair<int, int> splitRoot(TreeState& tree, int root, const QString& key);
    static bool higherPriority(const NodeState& a, const NodeState& b);
    int insertBalanced(TreeState& tree, const QString& key);
    void editPageKey(int id, const QString& key, bool insert);
    int insertPageKey(TreeState& tree, const QString& key, const PageStep& step = {});
    static void removePageKey(TreeState& tree, int pageId, const QString& key,
                              const PageStep& step);
    static void appendPageLayout(const TreeState& tree, const SnapshotOptions& options,
                                 QVariantList& nodes, QVariantList& edges);

    void appendSearchFrames(QVector<QVariantMap>& frames, const QVector<TreeState>& trees,
                            int treeId, const QString& key, const QString& operation) const;
    void appendAvlRebalanceFrames(QVector<QVariantMap>& frames, QVector<TreeState>& trees,
                                  int treeId, int insertedId, const QString& operation) const;
    void appendRbFixupFrames(QVector<QVariantMap>& frames, QVector<TreeState>& trees, int treeId,
                             int insertedId, const QString& operation) const;
    void appendSplayFrames(QVector<QVariantMap>& frames, QVector<TreeState>& trees, int treeId,
                           int nodeId, const QString& operation) const;
    void appendFinalFrame(QVector<QVariantMap>& frames, const QVector<TreeState>& trees,
                          const QString& operation, const QString& pivot = QString()) const;
};
