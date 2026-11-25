#include "treecontroller.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <limits>

TreeController::TreeController(QObject* parent) : QObject(parent) {
    connect(&m_timer, &QTimer::timeout, this, &TreeController::tick);
}

QString TreeController::frameLabel() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return m_message;
    }
    const QString label = m_frames.at(m_step).data.value(QStringLiteral("label")).toString();
    return label.isEmpty() ? m_message : label;
}

int TreeController::frameDuration() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return 980;
    }
    return m_frames.at(m_step).data.value(QStringLiteral("duration"), 980).toInt();
}

int TreeController::frameDelay() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return 0;
    }
    return m_frames.at(m_step).data.value(QStringLiteral("delay"), 0).toInt();
}

QString TreeController::normalizeKey(QString key) {
    key = key.trimmed();
    if (key.isEmpty()) {
        return {};
    }

    bool negative = key.startsWith('-');
    if (negative || key.startsWith('+')) {
        key.remove(0, 1);
    }
    if (key.isEmpty()) {
        return {};
    }
    for (const QChar character : key) {
        if (!character.isDigit()) {
            return {};
        }
    }

    int first = 0;
    while (first + 1 < key.size() && key[first] == QChar('0')) {
        ++first;
    }
    key = key.mid(first);
    return negative && key != QStringLiteral("0") ? QStringLiteral("-") + key : key;
}

int TreeController::compareKeys(const QString& left, const QString& right) {
    const QString a = normalizeKey(left);
    const QString b = normalizeKey(right);
    const bool negativeA = a.startsWith('-');
    const bool negativeB = b.startsWith('-');
    if (negativeA != negativeB) {
        return negativeA ? -1 : 1;
    }

    const QString digitsA = negativeA ? a.mid(1) : a;
    const QString digitsB = negativeB ? b.mid(1) : b;
    int result = 0;
    if (digitsA.size() != digitsB.size()) {
        result = digitsA.size() < digitsB.size() ? -1 : 1;
    } else if (digitsA != digitsB) {
        result = digitsA < digitsB ? -1 : 1;
    }
    return negativeA ? -result : result;
}

bool TreeController::isValidTreeType(const QString& type) {
    return type == QStringLiteral("AVL") || type == QStringLiteral("RB") ||
           type == QStringLiteral("Treap") || type == QStringLiteral("B-tree") ||
           type == QStringLiteral("Splay");
}

void TreeController::setSpeed(double value) {
    value = std::clamp(value, 0.1, 10.0);
    if (qFuzzyCompare(value, m_speed)) {
        return;
    }
    m_speed = value;
    emit speedChanged();
    if (m_playing) {
        m_timer.start(std::max(1, qRound(m_frameDelay / m_speed)));
    }
}

int TreeController::treeIndex(int id) const {
    for (int index = 0; index < m_treeStates.size(); ++index) {
        if (m_treeStates[index].id == id) {
            return index;
        }
    }
    return -1;
}

TreeController::TreeState* TreeController::treeForId(int id) {
    const int index = treeIndex(id);
    return index < 0 ? nullptr : &m_treeStates[index];
}

const TreeController::TreeState* TreeController::treeForId(int id) const {
    const int index = treeIndex(id);
    return index < 0 ? nullptr : &m_treeStates[index];
}

QVector<QString> TreeController::keysOf(const TreeState& tree) {
    if (tree.type == QStringLiteral("B-tree")) {
        QStringList keys;
        for (const Page& page : tree.pages) {
            keys.append(page.keys);
        }
        std::sort(keys.begin(), keys.end(),
                  [](const QString& a, const QString& b) { return compareKeys(a, b) < 0; });
        return keys;
    }
    QVector<int> order;
    collectInOrder(tree, tree.root, order);
    QVector<QString> result;
    result.reserve(order.size());
    for (const int id : order) {
        result.push_back(tree.nodes.value(id).key);
    }
    return result;
}

QVariantList TreeController::keysVariant(const TreeState& tree) {
    QVariantList result;
    for (const QString& key : keysOf(tree)) {
        result.push_back(key);
    }
    return result;
}

void TreeController::refreshTreesVariant() {
    m_trees.clear();
    for (const TreeState& tree : m_treeStates) {
        QVariantMap value;
        value[QStringLiteral("id")] = tree.id;
        value[QStringLiteral("type")] = tree.type;
        value[QStringLiteral("degree")] = tree.degree;
        value[QStringLiteral("keys")] = keysVariant(tree);
        value[QStringLiteral("x")] = tree.position.x();
        value[QStringLiteral("y")] = tree.position.y();
        m_trees.push_back(value);
    }
}

void TreeController::setMessage(const QString& message) {
    m_message = message;
    emit frameChanged();
}

void TreeController::settleCurrentAnimation() {
    if (!m_frames.isEmpty() && m_step < m_frames.size() - 1) {
        finish();
    } else {
        pause();
    }
    if (m_operationPrimaryTreeId != 0 || m_operationSecondaryTreeId != 0) {
        m_operationPrimaryTreeId = 0;
        m_operationSecondaryTreeId = 0;
        emit operationTreesChanged();
    }
}

void TreeController::createTree(const QString& requestedType, int degree) {
    const QString type = isValidTreeType(requestedType) ? requestedType : QStringLiteral("AVL");
    settleCurrentAnimation();
    m_frames.clear();
    m_step = 0;
    m_message.clear();
    m_operation.clear();
    m_splitPivot.clear();
    m_operationPrimaryTreeId = 0;
    m_operationSecondaryTreeId = 0;
    emit operationTreesChanged();

    TreeState tree;
    tree.id = m_nextTreeId++;
    tree.type = type;
    tree.degree = std::clamp(degree, 2, 8);
    tree.position =
        QPointF(80 + (m_treeStates.size() % 3) * 380, 80 + (m_treeStates.size() / 3) * 280);
    m_treeStates.push_back(tree);
    refreshTreesVariant();
    emit treesChanged();
    rebuild();
}

void TreeController::deleteTree(int id) {
    const int index = treeIndex(id);
    if (index < 0) {
        return;
    }
    settleCurrentAnimation();
    m_treeStates.removeAt(index);
    m_frames.clear();
    m_step = 0;
    m_message.clear();
    m_operation.clear();
    m_splitPivot.clear();
    m_operationPrimaryTreeId = 0;
    m_operationSecondaryTreeId = 0;
    emit operationTreesChanged();
    refreshTreesVariant();
    emit treesChanged();
    rebuild();
}

int TreeController::height(const TreeState& tree, int nodeId) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
        return 0;
    }
    const NodeState node = tree.nodes.value(nodeId);
    return 1 + std::max(height(tree, node.left), height(tree, node.right));
}

int TreeController::balanceFactor(const TreeState& tree, int nodeId) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
        return 0;
    }
    const NodeState node = tree.nodes.value(nodeId);
    return height(tree, node.left) - height(tree, node.right);
}

int TreeController::subtreeMinimum(const TreeState& tree, int nodeId) {
    int current = nodeId;
    while (current >= 0 && tree.nodes.contains(current) && tree.nodes.value(current).left >= 0) {
        current = tree.nodes.value(current).left;
    }
    return current;
}

int TreeController::subtreeMaximum(const TreeState& tree, int nodeId) {
    int current = nodeId;
    while (current >= 0 && tree.nodes.contains(current) && tree.nodes.value(current).right >= 0) {
        current = tree.nodes.value(current).right;
    }
    return current;
}

void TreeController::collectInOrder(const TreeState& tree, int nodeId, QVector<int>& result) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
        return;
    }
    const NodeState node = tree.nodes.value(nodeId);
    collectInOrder(tree, node.left, result);
    result.push_back(nodeId);
    collectInOrder(tree, node.right, result);
}

void TreeController::collectReachable(const TreeState& tree, int nodeId, QSet<int>& result) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId) || result.contains(nodeId)) {
        return;
    }
    result.insert(nodeId);
    const NodeState node = tree.nodes.value(nodeId);
    collectReachable(tree, node.left, result);
    collectReachable(tree, node.right, result);
}

void TreeController::setParentLink(TreeState& tree, int parentId, int oldChildId, int newChildId) {
    if (parentId < 0 || !tree.nodes.contains(parentId)) {
        tree.root = newChildId;
    } else {
        NodeState parent = tree.nodes.value(parentId);
        if (parent.left == oldChildId) {
            parent.left = newChildId;
        } else if (parent.right == oldChildId) {
            parent.right = newChildId;
        }
        tree.nodes.insert(parentId, parent);
    }
    if (newChildId >= 0 && tree.nodes.contains(newChildId)) {
        NodeState child = tree.nodes.value(newChildId);
        child.parent = parentId;
        tree.nodes.insert(newChildId, child);
    }
}

int TreeController::rotateLeft(TreeState& tree, int pivotId) {
    if (pivotId < 0 || !tree.nodes.contains(pivotId)) {
        return pivotId;
    }
    NodeState pivot = tree.nodes.value(pivotId);
    if (pivot.right < 0 || !tree.nodes.contains(pivot.right)) {
        return pivotId;
    }

    const int childId = pivot.right;
    NodeState child = tree.nodes.value(childId);
    const int parentId = pivot.parent;
    const int middleId = child.left;
    setParentLink(tree, parentId, pivotId, childId);

    pivot.right = middleId;
    pivot.parent = childId;
    tree.nodes.insert(pivotId, pivot);
    if (middleId >= 0 && tree.nodes.contains(middleId)) {
        NodeState middle = tree.nodes.value(middleId);
        middle.parent = pivotId;
        tree.nodes.insert(middleId, middle);
    }
    child.left = pivotId;
    child.parent = parentId;
    tree.nodes.insert(childId, child);
    return childId;
}

int TreeController::rotateRight(TreeState& tree, int pivotId) {
    if (pivotId < 0 || !tree.nodes.contains(pivotId)) {
        return pivotId;
    }
    NodeState pivot = tree.nodes.value(pivotId);
    if (pivot.left < 0 || !tree.nodes.contains(pivot.left)) {
        return pivotId;
    }

    const int childId = pivot.left;
    NodeState child = tree.nodes.value(childId);
    const int parentId = pivot.parent;
    const int middleId = child.right;
    setParentLink(tree, parentId, pivotId, childId);

    pivot.left = middleId;
    pivot.parent = childId;
    tree.nodes.insert(pivotId, pivot);
    if (middleId >= 0 && tree.nodes.contains(middleId)) {
        NodeState middle = tree.nodes.value(middleId);
        middle.parent = pivotId;
        tree.nodes.insert(middleId, middle);
    }
    child.right = pivotId;
    child.parent = parentId;
    tree.nodes.insert(childId, child);
    return childId;
}

bool TreeController::isRed(const TreeState& tree, int nodeId) {
    return nodeId >= 0 && tree.nodes.contains(nodeId) &&
           tree.nodes.value(nodeId).color == QStringLiteral("#e98b91");
}

bool TreeController::rbInvariantValid(const TreeState& tree) {
    if (tree.root < 0 || !tree.nodes.contains(tree.root) || isRed(tree, tree.root)) {
        return tree.nodes.isEmpty();
    }
    QSet<int> visited;
    const std::function<int(int)> blackHeight = [&](int nodeId) -> int {
        if (nodeId < 0) {
            return 1;
        }
        if (!tree.nodes.contains(nodeId) || visited.contains(nodeId)) {
            return -1;
        }
        visited.insert(nodeId);
        const NodeState node = tree.nodes.value(nodeId);
        if (isRed(tree, nodeId) && (isRed(tree, node.left) || isRed(tree, node.right))) {
            return -1;
        }
        const int left = blackHeight(node.left);
        const int right = blackHeight(node.right);
        if (left < 0 || left != right) {
            return -1;
        }
        return left + (isRed(tree, nodeId) ? 0 : 1);
    };
    return blackHeight(tree.root) > 0 && visited.size() == tree.nodes.size();
}

void TreeController::fixRbInsert(TreeState& tree, int nodeId) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
        return;
    }
    NodeState inserted = tree.nodes.value(nodeId);
    inserted.color = QStringLiteral("#e98b91");
    tree.nodes.insert(nodeId, inserted);

    int current = nodeId;
    while (current != tree.root && current >= 0 && tree.nodes.contains(current)) {
        const int parentId = tree.nodes.value(current).parent;
        if (!isRed(tree, parentId)) {
            break;
        }
        const int grandId = tree.nodes.value(parentId).parent;
        if (grandId < 0 || !tree.nodes.contains(grandId)) {
            break;
        }
        const bool parentIsLeft = tree.nodes.value(grandId).left == parentId;
        const int uncleId =
            parentIsLeft ? tree.nodes.value(grandId).right : tree.nodes.value(grandId).left;
        if (isRed(tree, uncleId)) {
            NodeState parent = tree.nodes.value(parentId);
            NodeState uncle = tree.nodes.value(uncleId);
            NodeState grand = tree.nodes.value(grandId);
            parent.color = QStringLiteral("#000000");
            uncle.color = QStringLiteral("#000000");
            grand.color = QStringLiteral("#e98b91");
            tree.nodes.insert(parentId, parent);
            tree.nodes.insert(uncleId, uncle);
            tree.nodes.insert(grandId, grand);
            current = grandId;
            continue;
        }

        if (parentIsLeft) {
            if (tree.nodes.value(parentId).right == current) {
                rotateLeft(tree, parentId);
                current = parentId;
            }
            const int newParentId = tree.nodes.value(current).parent;
            if (newParentId >= 0 && tree.nodes.contains(newParentId)) {
                NodeState parent = tree.nodes.value(newParentId);
                parent.color = QStringLiteral("#000000");
                tree.nodes.insert(newParentId, parent);
                const int newGrandId = parent.parent;
                if (newGrandId >= 0 && tree.nodes.contains(newGrandId)) {
                    NodeState grand = tree.nodes.value(newGrandId);
                    grand.color = QStringLiteral("#e98b91");
                    tree.nodes.insert(newGrandId, grand);
                    rotateRight(tree, newGrandId);
                }
            }
        } else {
            if (tree.nodes.value(parentId).left == current) {
                rotateRight(tree, parentId);
                current = parentId;
            }
            const int newParentId = tree.nodes.value(current).parent;
            if (newParentId >= 0 && tree.nodes.contains(newParentId)) {
                NodeState parent = tree.nodes.value(newParentId);
                parent.color = QStringLiteral("#000000");
                tree.nodes.insert(newParentId, parent);
                const int newGrandId = parent.parent;
                if (newGrandId >= 0 && tree.nodes.contains(newGrandId)) {
                    NodeState grand = tree.nodes.value(newGrandId);
                    grand.color = QStringLiteral("#e98b91");
                    tree.nodes.insert(newGrandId, grand);
                    rotateLeft(tree, newGrandId);
                }
            }
        }
        break;
    }

    if (tree.root >= 0 && tree.nodes.contains(tree.root)) {
        NodeState root = tree.nodes.value(tree.root);
        root.color = QStringLiteral("#000000");
        tree.nodes.insert(tree.root, root);
    }
}

void TreeController::rebuildRb(TreeState& tree) {
    QVector<NodeState> nodes;
    nodes.reserve(tree.nodes.size());
    for (const NodeState& node : tree.nodes) {
        nodes.push_back(node);
    }
    std::sort(nodes.begin(), nodes.end(), [](const NodeState& left, const NodeState& right) {
        return TreeController::compareKeys(left.key, right.key) < 0;
    });

    TreeState rebuilt = tree;
    rebuilt.root = -1;
    rebuilt.nodes.clear();
    for (NodeState node : nodes) {
        node.parent = -1;
        node.left = -1;
        node.right = -1;
        node.color = QStringLiteral("#e98b91");
        const int insertedId = insertExistingNode(rebuilt, node);
        fixRbInsert(rebuilt, insertedId);
    }
    tree = rebuilt;
}

int TreeController::insertExistingNode(TreeState& tree, NodeState node) {
    node.parent = -1;
    node.left = -1;
    node.right = -1;
    if (tree.root < 0) {
        tree.root = node.id;
        tree.nodes.insert(node.id, node);
        return node.id;
    }

    int current = tree.root;
    while (true) {
        NodeState parent = tree.nodes.value(current);
        if (compareKeys(node.key, parent.key) < 0) {
            if (parent.left < 0) {
                parent.left = node.id;
                node.parent = current;
                tree.nodes.insert(current, parent);
                tree.nodes.insert(node.id, node);
                return node.id;
            }
            current = parent.left;
        } else {
            if (parent.right < 0) {
                parent.right = node.id;
                node.parent = current;
                tree.nodes.insert(current, parent);
                tree.nodes.insert(node.id, node);
                return node.id;
            }
            current = parent.right;
        }
    }
}

int TreeController::insertNode(TreeState& tree, const QString& key) {
    NodeState node;
    node.id = m_nextNodeId++;
    node.key = key;
    node.color = tree.type == QStringLiteral("RB")      ? QStringLiteral("#e98b91")
                 : tree.type == QStringLiteral("Treap") ? QStringLiteral("#86b7a8")
                                                        : QStringLiteral("#7e9cd4");
    node.priority = tree.type == QStringLiteral("Treap")
                        ? static_cast<int>(QRandomGenerator::global()->bounded(1000)) + 1
                        : 0;
    insertExistingNode(tree, node);
    if (tree.type == "Treap") {
        int parent = tree.nodes.value(node.id).parent;
        while (parent >= 0 && higherPriority(node, tree.nodes.value(parent))) {
            if (tree.nodes.value(parent).left == node.id) {
                rotateRight(tree, parent);
            } else {
                rotateLeft(tree, parent);
            }
            parent = tree.nodes.value(node.id).parent;
        }
    }
    return node.id;
}

bool TreeController::removeNode(TreeState& tree, int nodeId) {
    if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
        return false;
    }

    NodeState target = tree.nodes.value(nodeId);
    if (target.left >= 0 && target.right >= 0) {
        const int successorId = subtreeMinimum(tree, target.right);
        NodeState successor = tree.nodes.value(successorId);
        if (successor.parent != nodeId) {
            setParentLink(tree, successor.parent, successorId, successor.right);
            successor.right = target.right;
            if (successor.right >= 0 && tree.nodes.contains(successor.right)) {
                NodeState right = tree.nodes.value(successor.right);
                right.parent = successorId;
                tree.nodes.insert(right.id, right);
            }
        }
        setParentLink(tree, target.parent, nodeId, successorId);
        successor.left = target.left;
        if (successor.left >= 0 && tree.nodes.contains(successor.left)) {
            NodeState left = tree.nodes.value(successor.left);
            left.parent = successorId;
            tree.nodes.insert(left.id, left);
        }
        successor.parent = target.parent;
        tree.nodes.insert(successorId, successor);
        tree.nodes.remove(nodeId);
        return true;
    }

    const NodeState removed = tree.nodes.value(nodeId);
    const int replacement = removed.left >= 0 ? removed.left : removed.right;
    setParentLink(tree, removed.parent, nodeId, replacement);
    tree.nodes.remove(nodeId);
    return true;
}

bool TreeController::higherPriority(const NodeState& a, const NodeState& b) {
    return a.priority > b.priority || (a.priority == b.priority && a.id < b.id);
}

int TreeController::mergeRoots(TreeState& tree, int left, int right) {
    if (left < 0 || right < 0) {
        return left < 0 ? right : left;
    }
    if (higherPriority(tree.nodes.value(left), tree.nodes.value(right))) {
        const int child = mergeRoots(tree, tree.nodes.value(left).right, right);
        tree.nodes[left].right = child;
        tree.nodes[child].parent = left;
        return left;
    }
    const int child = mergeRoots(tree, left, tree.nodes.value(right).left);
    tree.nodes[right].left = child;
    tree.nodes[child].parent = right;
    return right;
}

std::pair<int, int> TreeController::splitRoot(TreeState& tree, int root, const QString& key) {
    if (root < 0) {
        return {-1, -1};
    }
    const NodeState node = tree.nodes.value(root);
    tree.nodes[root].parent = -1;
    if (compareKeys(node.key, key) < 0) {
        auto [left, right] = splitRoot(tree, node.right, key);
        tree.nodes[root].right = left;
        if (left >= 0) {
            tree.nodes[left].parent = root;
        }
        return {root, right};
    }
    auto [left, right] = splitRoot(tree, node.left, key);
    tree.nodes[root].left = right;
    if (right >= 0) {
        tree.nodes[right].parent = root;
    }
    return {left, root};
}

int TreeController::insertBalanced(TreeState& tree, const QString& key) {
    if (tree.type == "B-tree") {
        return insertPageKey(tree, key);
    }
    const int id = insertNode(tree, key);
    if (tree.type == "RB") {
        fixRbInsert(tree, id);
    }
    if (tree.type == "AVL") {
        int current = tree.nodes.value(id).parent;
        while (current >= 0) {
            const int factor = balanceFactor(tree, current);
            if (factor > 1) {
                const int child = tree.nodes.value(current).left;
                if (balanceFactor(tree, child) < 0) {
                    rotateLeft(tree, child);
                }
                current = rotateRight(tree, current);
            } else if (factor < -1) {
                const int child = tree.nodes.value(current).right;
                if (balanceFactor(tree, child) > 0) {
                    rotateRight(tree, child);
                }
                current = rotateLeft(tree, current);
            }
            current = tree.nodes.value(current).parent;
        }
    }
    return id;
}

QVariantMap TreeController::snapshot(const QVector<TreeState>& trees) const {
    SnapshotOptions options;
    return snapshot(trees, options);
}

QVariantMap TreeController::snapshot(const QVector<TreeState>& trees,
                                     const SnapshotOptions& options) const {
    QVariantMap frame;
    frame[QStringLiteral("operation")] = options.operation;
    frame[QStringLiteral("phase")] = options.phase;
    frame[QStringLiteral("pivot")] = options.pivot;
    frame[QStringLiteral("duration")] = options.duration;
    frame[QStringLiteral("delay")] = options.delay;

    QVariantList nodes;
    QVariantList edges;
    for (const TreeState& tree : trees) {
        if (tree.type == "B-tree") {
            appendPageLayout(tree, options, nodes, edges);
            continue;
        }
        if (tree.nodes.isEmpty()) {
            continue;
        }

        QHash<int, int> depths;
        QHash<int, qreal> positions;
        QSet<int> placed;
        const qreal rootX = tree.position.x() + 150.0;
        const qreal rootY = tree.position.y() + 54.0;
        const qreal siblingGap = 34.0;
        const int treeHeight = std::max(1, height(tree, tree.root));
        const qreal singleChildOffset =
            std::max<qreal>(6.0, std::min<qreal>(38.0, 420.0 / treeHeight));
        const qreal minimumVerticalGap = 112.0;
        const qreal nodeHeight = 36.0;
        const qreal tangentLimit = std::tan(qDegreesToRadians(69.0));
        const auto nodeWidth = [&](int nodeId) -> qreal {
            if (nodeId < 0 || !tree.nodes.contains(nodeId)) {
                return 0.0;
            }
            return std::max<qreal>(46.0, tree.nodes.value(nodeId).key.size() * 8.0 + 24.0);
        };
        QHash<int, qreal> subtreeWidths;
        const std::function<qreal(int)> measureSubtree = [&](int nodeId) -> qreal {
            if (nodeId < 0 || !tree.nodes.contains(nodeId) || placed.contains(nodeId)) {
                return 0.0;
            }
            const NodeState node = tree.nodes.value(nodeId);
            const qreal leftWidth = measureSubtree(node.left);
            const qreal rightWidth = measureSubtree(node.right);
            qreal childrenWidth = leftWidth + rightWidth;
            if (leftWidth > 0.0 && rightWidth > 0.0) {
                childrenWidth += siblingGap;
            } else if (leftWidth > 0.0 || rightWidth > 0.0) {
                childrenWidth += 2.0 * singleChildOffset;
            }
            const qreal width = std::max(nodeWidth(nodeId), childrenWidth);
            subtreeWidths.insert(nodeId, width);
            return width;
        };
        const std::function<void(int, qreal, int)> placeSubtree = [&](int nodeId, qreal center,
                                                                      int depth) {
            if (nodeId < 0 || !tree.nodes.contains(nodeId) || placed.contains(nodeId)) {
                return;
            }
            const NodeState node = tree.nodes.value(nodeId);
            placed.insert(nodeId);
            depths[nodeId] = depth;
            positions[nodeId] = center;

            const qreal leftWidth = subtreeWidths.value(node.left);
            const qreal rightWidth = subtreeWidths.value(node.right);
            const bool hasLeft = leftWidth > 0.0;
            const bool hasRight = rightWidth > 0.0;
            const qreal childrenWidth = leftWidth + rightWidth +
                                        ((hasLeft && hasRight)   ? siblingGap
                                         : (hasLeft || hasRight) ? 2.0 * singleChildOffset
                                                                 : 0.0);
            const qreal childrenStart = center - childrenWidth / 2.0;
            if (node.left >= 0 && node.right >= 0) {
                placeSubtree(node.left, childrenStart + leftWidth / 2.0, depth + 1);
                placeSubtree(node.right, childrenStart + leftWidth + siblingGap + rightWidth / 2.0,
                             depth + 1);
            } else if (node.left >= 0) {
                placeSubtree(node.left, center - singleChildOffset, depth + 1);
            } else if (node.right >= 0) {
                placeSubtree(node.right, center + singleChildOffset, depth + 1);
            }
        };
        measureSubtree(tree.root);
        placeSubtree(tree.root, rootX, 0);
        const qreal detachedSpacing = 72.0;

        QVector<int> ids;
        ids.reserve(tree.nodes.size());
        for (auto iterator = tree.nodes.cbegin(); iterator != tree.nodes.cend(); ++iterator) {
            ids.push_back(iterator.key());
        }
        std::sort(ids.begin(), ids.end());
        int detachedOrder = 0;
        for (const int nodeId : ids) {
            if (!placed.contains(nodeId)) {
                positions[nodeId] = rootX + detachedOrder++ * detachedSpacing;
                depths[nodeId] = 0;
            }
        }

        QHash<int, qreal> maximumHorizontalByDepth;
        int maximumDepth = 0;
        for (const int nodeId : ids) {
            maximumDepth = std::max(maximumDepth, depths.value(nodeId));
            const NodeState node = tree.nodes.value(nodeId);
            for (const int childId : {node.left, node.right}) {
                if (childId < 0 || !positions.contains(childId)) {
                    continue;
                }
                const qreal horizontalDistance =
                    std::abs(positions.value(childId) - positions.value(nodeId));
                maximumHorizontalByDepth[depths.value(nodeId)] = std::max(
                    maximumHorizontalByDepth.value(depths.value(nodeId)), horizontalDistance);
            }
        }
        QVector<qreal> depthY(maximumDepth + 1, rootY);
        for (int depth = 1; depth <= maximumDepth; ++depth) {
            const qreal horizontalDistance = maximumHorizontalByDepth.value(depth - 1);
            const qreal verticalGap =
                std::max(minimumVerticalGap, nodeHeight + horizontalDistance / tangentLimit);
            depthY[depth] = depthY[depth - 1] + verticalGap;
        }

        for (const int nodeId : ids) {
            const NodeState node = tree.nodes.value(nodeId);
            QString status = QStringLiteral("stable");
            if (options.removing.contains(nodeId)) {
                status = QStringLiteral("removing");
            } else if (options.appearing.contains(nodeId)) {
                status = QStringLiteral("appearing");
            } else if (options.moving.contains(nodeId)) {
                status = QStringLiteral("moving");
            } else if (options.searching.contains(nodeId)) {
                status = QStringLiteral("searching");
            }

            const qreal defaultOpacity = status == QStringLiteral("removing")    ? 0.38
                                         : status == QStringLiteral("appearing") ? 0.72
                                                                                 : 1.0;
            const qreal defaultScale = status == QStringLiteral("appearing") ? 0.72 : 1.0;
            const QPointF calculatedPosition(positions.value(nodeId),
                                             depthY.value(depths.value(nodeId), rootY));
            const QPointF position = options.positions.value(nodeId, calculatedPosition);
            QVariantMap visual;
            visual[QStringLiteral("nodeId")] = node.id;
            visual[QStringLiteral("treeId")] = tree.id;
            visual[QStringLiteral("key")] = node.key;
            visual[QStringLiteral("x")] = position.x();
            visual[QStringLiteral("y")] = position.y();
            visual[QStringLiteral("depth")] = depths.value(nodeId);
            visual[QStringLiteral("parentId")] = node.parent;
            visual[QStringLiteral("parent")] = node.parent;
            QString visualColor = options.colors.value(node.id, node.color);
            if (status == QStringLiteral("searching")) {
                visualColor = QStringLiteral("#d94b4b");
            } else if (status == QStringLiteral("moving")) {
                visualColor = QStringLiteral("#c95b3d");
            } else if (tree.type != "RB" && !options.colors.contains(node.id) &&
                       status == QStringLiteral("removing")) {
                visualColor = QStringLiteral("#d66b6b");
            }
            visual[QStringLiteral("color")] = visualColor;
            visual[QStringLiteral("status")] = status;
            visual[QStringLiteral("opacity")] = options.opacity.value(node.id, defaultOpacity);
            visual[QStringLiteral("scale")] = options.scale.value(node.id, defaultScale);
            visual[QStringLiteral("nodeType")] = tree.type;
            visual[QStringLiteral("priority")] = node.priority;
            visual[QStringLiteral("operation")] = options.operation;
            nodes.push_back(visual);

            const auto addEdge = [&](int childId) {
                if (childId < 0 || !tree.nodes.contains(childId)) {
                    return;
                }
                const QString edgeId = QString::number(tree.id) + QStringLiteral(":") +
                                       QString::number(node.id) + QStringLiteral(":") +
                                       QString::number(childId);
                QVariantMap edge;
                edge[QStringLiteral("edgeId")] = edgeId;
                edge[QStringLiteral("treeId")] = tree.id;
                edge[QStringLiteral("parentId")] = node.id;
                edge[QStringLiteral("childId")] = childId;
                edge[QStringLiteral("x1")] = positions.value(node.id);
                edge[QStringLiteral("y1")] =
                    depthY.value(depths.value(node.id), rootY) + nodeHeight / 2.0;
                edge[QStringLiteral("x2")] = positions.value(childId);
                edge[QStringLiteral("y2")] =
                    depthY.value(depths.value(childId), rootY) + nodeHeight / 2.0;
                edge[QStringLiteral("status")] =
                    options.removing.contains(node.id) || options.removing.contains(childId)
                        ? QStringLiteral("removing")
                        : QStringLiteral("stable");
                qreal edgeOpacity =
                    options.hideEdges ? 0.0
                    : options.removing.contains(node.id) || options.removing.contains(childId)
                        ? 0.35
                        : 1.0;
                if (options.opacity.contains(node.id)) {
                    edgeOpacity = std::min(edgeOpacity, options.opacity.value(node.id));
                }
                if (options.opacity.contains(childId)) {
                    edgeOpacity = std::min(edgeOpacity, options.opacity.value(childId));
                }
                edge[QStringLiteral("opacity")] = edgeOpacity;
                edge[QStringLiteral("operation")] = options.operation;
                edges.push_back(edge);
            };
            addEdge(node.left);
            addEdge(node.right);
        }
    }
    frame[QStringLiteral("nodes")] = nodes;
    frame[QStringLiteral("edges")] = edges;
    return frame;
}

QString TreeController::snapshotSignature(const QVariantMap& frame) const {
    QString signature =
        frame.value(QStringLiteral("operation")).toString() == QStringLiteral("complete")
            ? QStringLiteral("|complete")
            : QString();
    signature += QStringLiteral("|phase:") + frame.value(QStringLiteral("phase")).toString();
    signature += frame.value("label").toString();
    const QVariantList nodes = frame.value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : nodes) {
        const QVariantMap node = value.toMap();
        signature += QStringLiteral("|n:%1:%2:%3:%4:%5:%6:%7:%8:%9")
                         .arg(node.value(QStringLiteral("nodeId")).toInt())
                         .arg(node.value(QStringLiteral("treeId")).toInt())
                         .arg(node.value(QStringLiteral("key")).toString())
                         .arg(node.value(QStringLiteral("x")).toDouble(), 0, 'f', 2)
                         .arg(node.value(QStringLiteral("y")).toDouble(), 0, 'f', 2)
                         .arg(node.value(QStringLiteral("parentId")).toInt())
                         .arg(node.value(QStringLiteral("color")).toString())
                         .arg(node.value(QStringLiteral("status")).toString())
                         .arg(node.value(QStringLiteral("opacity")).toDouble(), 0, 'f', 2);
    }
    const QVariantList edges = frame.value(QStringLiteral("edges")).toList();
    for (const QVariant& value : edges) {
        const QVariantMap edge = value.toMap();
        signature += QStringLiteral("|e:%1:%2:%3:%4:%5:%6:%7")
                         .arg(edge.value(QStringLiteral("edgeId")).toString())
                         .arg(edge.value(QStringLiteral("x1")).toDouble(), 0, 'f', 2)
                         .arg(edge.value(QStringLiteral("y1")).toDouble(), 0, 'f', 2)
                         .arg(edge.value(QStringLiteral("x2")).toDouble(), 0, 'f', 2)
                         .arg(edge.value(QStringLiteral("y2")).toDouble(), 0, 'f', 2)
                         .arg(edge.value(QStringLiteral("status")).toString())
                         .arg(edge.value(QStringLiteral("opacity")).toDouble(), 0, 'f', 2);
    }
    return signature;
}

void TreeController::appendFrame(QVector<AnimationFrame>& frames, const QVariantMap& frame) const {
    const QString signature = snapshotSignature(frame);
    if (!frames.isEmpty() && frames.constLast().signature == signature) {
        return;
    }
    frames.push_back({frame, signature});
}

QVariantMap TreeController::stableSnapshot(const QVector<TreeState>& trees,
                                           const QString& operation, const QString& pivot) const {
    SnapshotOptions options;
    options.operation = operation;
    options.pivot = pivot;
    return snapshot(trees, options);
}

void TreeController::beginAnimation(const QVector<QVariantMap>& frames, const QString& message,
                                    int intervalMs, bool autoplay) {
    m_frames.clear();
    QVector<AnimationFrame> unique;
    unique.reserve(frames.size());
    for (const QVariantMap& rawFrame : frames) {
        QVariantMap frame = rawFrame;
        const QString phase = frame.value(QStringLiteral("operation")).toString();
        const QString detailPhase = frame.value(QStringLiteral("phase")).toString();
        bool searching = false;
        bool moving = false;
        bool appearing = false;
        bool removing = false;
        for (const QVariant& value : frame.value(QStringLiteral("nodes")).toList()) {
            const QString status = value.toMap().value(QStringLiteral("status")).toString();
            searching = searching || status == QStringLiteral("searching");
            moving = moving || status == QStringLiteral("moving");
            appearing = appearing || status == QStringLiteral("appearing");
            removing = removing || status == QStringLiteral("removing");
        }
        QString label;
        if (phase == QStringLiteral("complete")) {
            label = QStringLiteral("Завершение операции");
        } else if (phase == QStringLiteral("insert") && searching) {
            label = QStringLiteral("Поиск места вставки");
        } else if (phase == QStringLiteral("insert") && appearing) {
            label = QStringLiteral("Появление новой вершины");
        } else if ((phase == QStringLiteral("avl-insert") || phase == QStringLiteral("rotation")) &&
                   moving) {
            label = QStringLiteral("Плавный поворот");
        } else if (phase == QStringLiteral("avl-balance") && searching) {
            label = QStringLiteral("Проверяем коэффициент баланса");
        } else if (phase == QStringLiteral("avl-balance") && moving) {
            label = QStringLiteral("AVL · выполняем поворот");
        } else if (phase == "rb-root") {
            label = QStringLiteral("Окрашиваем корень в чёрный");
        } else if (phase == "rb-left" || phase == "rb-right") {
            label = phase == "rb-left" ? QStringLiteral("Левый поворот")
                                       : QStringLiteral("Правый поворот");
        } else if (phase == "rb-insert") {
            label = QStringLiteral("Проверяем красную вершину и её родителя");
        } else if (phase == QStringLiteral("rb-recolor") ||
                   phase == QStringLiteral("rb-delete-recolor")) {
            label = QStringLiteral("Перекраска и восстановление инвариантов");
        } else if (phase == QStringLiteral("rb-delete-replacement")) {
            label = QStringLiteral("КЧД · выбираем replacement");
        } else if (phase == QStringLiteral("rb-delete-remove")) {
            label = QStringLiteral("КЧД · удаляем вершину");
        } else if (phase == QStringLiteral("rb-delete-double-black")) {
            label = QStringLiteral("КЧД · устраняем двойную чёрную вершину");
        } else if (phase == QStringLiteral("rb-delete-left-rotate")) {
            label = QStringLiteral("КЧД · левый поворот при удалении");
        } else if (phase == QStringLiteral("rb-delete-right-rotate")) {
            label = QStringLiteral("КЧД · правый поворот при удалении");
        } else if (phase == QStringLiteral("rb-delete-settle")) {
            label = QStringLiteral("КЧД · стабилизация после удаления");
        } else if (phase == QStringLiteral("rb-delete-rebuild")) {
            label = QStringLiteral("КЧД · восстановление структуры");
        } else if (phase == QStringLiteral("remove") && searching) {
            label = QStringLiteral("Поиск удаляемой вершины");
        } else if (phase == QStringLiteral("remove") && removing) {
            label = QStringLiteral("Затухание удаляемой вершины");
        } else if (phase == QStringLiteral("remove-replacement")) {
            label = QStringLiteral("Перемещение replacement-вершины");
        } else if (phase == QStringLiteral("splay") && searching) {
            label = QStringLiteral("Splay · поиск вершины");
        } else if (phase == QStringLiteral("splay") && moving) {
            label = QStringLiteral("Splay · отдельная ротация");
        } else if (phase == QStringLiteral("splay-delete") &&
                   detailPhase == QStringLiteral("splay-delete-root")) {
            label = QStringLiteral("Splay · удаляем корень");
        } else if (phase == QStringLiteral("splay-delete") &&
                   detailPhase == QStringLiteral("splay-delete-split")) {
            label = QStringLiteral("Splay · разделяем поддеревья");
        } else if (phase == QStringLiteral("splay-delete") &&
                   detailPhase == QStringLiteral("splay-delete-join")) {
            label = QStringLiteral("Splay · присоединяем правое поддерево");
        } else if (phase == QStringLiteral("splay-delete") && moving) {
            label = QStringLiteral("Splay · ротация при удалении");
        } else if (phase == QStringLiteral("treap-delete") &&
                   detailPhase == QStringLiteral("treap-delete-compare")) {
            label = QStringLiteral("Treap · сравнение при удалении");
        } else if (phase == QStringLiteral("treap-delete") &&
                   detailPhase == QStringLiteral("treap-delete-cut")) {
            label = QStringLiteral("Treap · разрыв связи");
        } else if (phase == QStringLiteral("treap-delete") &&
                   detailPhase == QStringLiteral("treap-delete-rewire")) {
            label = QStringLiteral("Treap · переназначение связи");
        } else if (phase == QStringLiteral("treap-delete") &&
                   detailPhase == QStringLiteral("treap-delete-remove")) {
            label = QStringLiteral("Treap · удаление вершины");
        } else if (phase == QStringLiteral("treap-delete") &&
                   detailPhase == QStringLiteral("treap-delete-settle")) {
            label = QStringLiteral("Treap · стабилизация после удаления");
        } else if (detailPhase == QStringLiteral("split-compare")) {
            label = QStringLiteral("Treap · сравнение с границей");
        } else if (detailPhase == QStringLiteral("split-descend-left")) {
            label = QStringLiteral("Treap · спуск в левое поддерево");
        } else if (detailPhase == QStringLiteral("split-descend-right")) {
            label = QStringLiteral("Treap · спуск в правое поддерево");
        } else if (detailPhase == QStringLiteral("split-rewire")) {
            label = QStringLiteral("Treap · переназначение связи");
        } else if (detailPhase == QStringLiteral("split-settle")) {
            label = QStringLiteral("Treap · стабилизация разделения");
        } else if (detailPhase == QStringLiteral("merge-compare")) {
            label = QStringLiteral("Treap · сравнение приоритетов");
        } else if (detailPhase == QStringLiteral("merge-start")) {
            label = QStringLiteral("Treap · подготовка к объединению");
        } else if (detailPhase == QStringLiteral("merge-cut")) {
            label = QStringLiteral("Treap · разрыв старой связи");
        } else if (detailPhase == QStringLiteral("merge-rewire")) {
            label = QStringLiteral("Treap · переназначение связи");
        } else if (detailPhase == QStringLiteral("merge-settle")) {
            label = QStringLiteral("Treap · стабилизация объединения");
        } else if (phase == QStringLiteral("split")) {
            label = QStringLiteral("Treap · разделение поддеревьев");
        } else if (phase == QStringLiteral("merge")) {
            label = QStringLiteral("Treap · переназначение связей");
        } else if (phase == QStringLiteral("convert")) {
            label = QStringLiteral("Создание преобразованного дерева");
        } else if (phase == QStringLiteral("batch-insert") && appearing) {
            label = QStringLiteral("Пакетное появление вершин");
        } else {
            label = QStringLiteral("Стабилизация структуры");
        }
        if (!frame.contains("label")) {
            frame[QStringLiteral("label")] = label;
        }
        appendFrame(unique, frame);
    }
    m_frames = unique;
    m_step = 0;
    m_message = message;
    m_frameDelay = std::max(120, intervalMs);
    const bool shouldPlay = autoplay && m_frames.size() > 1;
    const bool wasPlaying = m_playing;
    m_playing = shouldPlay;
    if (m_playing) {
        m_timer.start(std::max(1, qRound(m_frameDelay / m_speed)));
    } else {
        m_timer.stop();
    }
    if (wasPlaying != m_playing) {
        emit playingChanged();
    }
    rebuild();
}

void TreeController::rebuild() {
    QVariantMap frame;
    if (m_step >= 0 && m_step < m_frames.size()) {
        frame = m_frames[m_step].data;
    } else {
        frame = stableSnapshot(m_treeStates);
    }
    m_nodes = frame.value(QStringLiteral("nodes")).toList();
    m_edges = frame.value(QStringLiteral("edges")).toList();
    m_operation = frame.value(QStringLiteral("operation")).toString();
    m_splitPivot = frame.value(QStringLiteral("pivot")).toString();
    emit frameChanged();
}

void TreeController::appendSearchFrames(QVector<QVariantMap>& frames,
                                        const QVector<TreeState>& trees, int treeId,
                                        const QString& key, const QString& operation) const {
    const TreeState* tree = nullptr;
    for (const TreeState& candidate : trees) {
        if (candidate.id == treeId) {
            tree = &candidate;
            break;
        }
    }
    if (!tree) {
        return;
    }

    int current = tree->root;
    while (current >= 0 && tree->nodes.contains(current)) {
        SnapshotOptions options;
        options.operation = operation;
        options.searching.insert(current);
        frames.push_back(snapshot(trees, options));
        const int comparison = compareKeys(key, tree->nodes.value(current).key);
        if (comparison == 0) {
            break;
        }
        current =
            comparison < 0 ? tree->nodes.value(current).left : tree->nodes.value(current).right;
    }
}

void TreeController::appendAvlRebalanceFrames(QVector<QVariantMap>& frames,
                                              QVector<TreeState>& trees, int treeId, int insertedId,
                                              const QString& operation) const {
    TreeState* tree = nullptr;
    for (TreeState& candidate : trees) {
        if (candidate.id == treeId) {
            tree = &candidate;
            break;
        }
    }
    if (!tree || insertedId < 0 || !tree->nodes.contains(insertedId)) {
        return;
    }

    int current = operation == "avl-delete" ? insertedId : tree->nodes.value(insertedId).parent;
    while (current >= 0 && tree->nodes.contains(current)) {
        const int balance = balanceFactor(*tree, current);
        const int parentId = tree->nodes.value(current).parent;
        if (balance > 1 || balance < -1) {
            SnapshotOptions highlight;
            highlight.operation = operation;
            highlight.searching.insert(current);
            const NodeState pivot = tree->nodes.value(current);
            if (balance > 1 && pivot.left >= 0) {
                highlight.searching.insert(pivot.left);
            }
            if (balance < -1 && pivot.right >= 0) {
                highlight.searching.insert(pivot.right);
            }
            frames.push_back(snapshot(trees, highlight));

            if (balance > 1 && balanceFactor(*tree, pivot.left) < 0) {
                SnapshotOptions first;
                first.operation = operation;
                first.moving.insert(pivot.left);
                frames.push_back(snapshot(trees, first));
                rotateLeft(*tree, pivot.left);
                SnapshotOptions intermediate;
                intermediate.moving.insert(pivot.left);
                intermediate.operation = operation;
                frames.push_back(snapshot(trees, intermediate));
            } else if (balance < -1 && balanceFactor(*tree, pivot.right) > 0) {
                SnapshotOptions first;
                first.operation = operation;
                first.moving.insert(pivot.right);
                frames.push_back(snapshot(trees, first));
                rotateRight(*tree, pivot.right);
                SnapshotOptions intermediate;
                intermediate.moving.insert(pivot.right);
                intermediate.operation = operation;
                frames.push_back(snapshot(trees, intermediate));
            }

            const int newRoot =
                balance > 1 ? rotateRight(*tree, current) : rotateLeft(*tree, current);
            SnapshotOptions rotated;
            rotated.operation = operation;
            rotated.moving.insert(newRoot);
            rotated.moving.insert(current);
            frames.push_back(snapshot(trees, rotated));
            SnapshotOptions stable;
            stable.operation = operation;
            frames.push_back(snapshot(trees, stable));
            current = tree->nodes.value(newRoot).parent;
        } else {
            current = parentId;
        }
    }
}

void TreeController::appendRbFixupFrames(QVector<QVariantMap>& frames, QVector<TreeState>& trees,
                                         int treeId, int insertedId,
                                         const QString& operation) const {
    TreeState* tree = nullptr;
    for (TreeState& candidate : trees) {
        if (candidate.id == treeId) {
            tree = &candidate;
            break;
        }
    }
    if (!tree || insertedId < 0 || !tree->nodes.contains(insertedId)) {
        return;
    }

    NodeState inserted = tree->nodes.value(insertedId);
    inserted.color = QStringLiteral("#e98b91");
    tree->nodes.insert(insertedId, inserted);
    SnapshotOptions insertedFrame;
    insertedFrame.operation = operation;
    insertedFrame.moving.insert(insertedId);
    frames.push_back(snapshot(trees, insertedFrame));

    int current = insertedId;
    while (current != tree->root && current >= 0 && tree->nodes.contains(current)) {
        const int parentId = tree->nodes.value(current).parent;
        if (!isRed(*tree, parentId)) {
            break;
        }
        const int grandId = tree->nodes.value(parentId).parent;
        if (grandId < 0 || !tree->nodes.contains(grandId)) {
            break;
        }
        const bool parentIsLeft = tree->nodes.value(grandId).left == parentId;
        const int uncleId =
            parentIsLeft ? tree->nodes.value(grandId).right : tree->nodes.value(grandId).left;
        if (isRed(*tree, uncleId)) {
            NodeState parent = tree->nodes.value(parentId);
            NodeState uncle = tree->nodes.value(uncleId);
            NodeState grand = tree->nodes.value(grandId);
            parent.color = QStringLiteral("#000000");
            uncle.color = QStringLiteral("#000000");
            grand.color = QStringLiteral("#e98b91");
            tree->nodes.insert(parentId, parent);
            tree->nodes.insert(uncleId, uncle);
            tree->nodes.insert(grandId, grand);
            SnapshotOptions recolor;
            recolor.operation = QStringLiteral("rb-recolor");
            recolor.colors.insert(parentId, parent.color);
            recolor.colors.insert(uncleId, uncle.color);
            recolor.colors.insert(grandId, grand.color);
            recolor.searching.insert(grandId);
            frames.push_back(snapshot(trees, recolor));
            current = grandId;
            continue;
        }

        if (parentIsLeft) {
            if (tree->nodes.value(parentId).right == current) {
                SnapshotOptions before;
                before.operation = operation;
                before.moving.insert(current);
                before.moving.insert(parentId);
                frames.push_back(snapshot(trees, before));
                rotateLeft(*tree, parentId);
                current = parentId;
                SnapshotOptions after;
                after.operation = parentIsLeft ? "rb-left" : "rb-right";
                after.moving.insert(current);
                frames.push_back(snapshot(trees, after));
            }
            const int newParentId = tree->nodes.value(current).parent;
            if (newParentId >= 0 && tree->nodes.contains(newParentId)) {
                NodeState parent = tree->nodes.value(newParentId);
                parent.color = QStringLiteral("#000000");
                tree->nodes.insert(newParentId, parent);
                const int newGrandId = parent.parent;
                if (newGrandId >= 0 && tree->nodes.contains(newGrandId)) {
                    NodeState grand = tree->nodes.value(newGrandId);
                    grand.color = QStringLiteral("#e98b91");
                    tree->nodes.insert(newGrandId, grand);
                    SnapshotOptions recolor;
                    recolor.operation = QStringLiteral("rb-recolor");
                    recolor.colors.insert(newParentId, parent.color);
                    recolor.colors.insert(newGrandId, grand.color);
                    frames.push_back(snapshot(trees, recolor));
                    rotateRight(*tree, newGrandId);
                    SnapshotOptions rotation;
                    rotation.operation = parentIsLeft ? "rb-right" : "rb-left";
                    rotation.moving.insert(newParentId);
                    rotation.moving.insert(newGrandId);
                    frames.push_back(snapshot(trees, rotation));
                }
            }
        } else {
            if (tree->nodes.value(parentId).left == current) {
                SnapshotOptions before;
                before.operation = operation;
                before.moving.insert(current);
                before.moving.insert(parentId);
                frames.push_back(snapshot(trees, before));
                rotateRight(*tree, parentId);
                current = parentId;
                SnapshotOptions after;
                after.operation = parentIsLeft ? "rb-left" : "rb-right";
                after.moving.insert(current);
                frames.push_back(snapshot(trees, after));
            }
            const int newParentId = tree->nodes.value(current).parent;
            if (newParentId >= 0 && tree->nodes.contains(newParentId)) {
                NodeState parent = tree->nodes.value(newParentId);
                parent.color = QStringLiteral("#000000");
                tree->nodes.insert(newParentId, parent);
                const int newGrandId = parent.parent;
                if (newGrandId >= 0 && tree->nodes.contains(newGrandId)) {
                    NodeState grand = tree->nodes.value(newGrandId);
                    grand.color = QStringLiteral("#e98b91");
                    tree->nodes.insert(newGrandId, grand);
                    SnapshotOptions recolor;
                    recolor.operation = QStringLiteral("rb-recolor");
                    recolor.colors.insert(newParentId, parent.color);
                    recolor.colors.insert(newGrandId, grand.color);
                    frames.push_back(snapshot(trees, recolor));
                    rotateLeft(*tree, newGrandId);
                    SnapshotOptions rotation;
                    rotation.operation = parentIsLeft ? "rb-right" : "rb-left";
                    rotation.moving.insert(newParentId);
                    rotation.moving.insert(newGrandId);
                    frames.push_back(snapshot(trees, rotation));
                }
            }
        }
        break;
    }

    if (tree->root >= 0 && tree->nodes.contains(tree->root)) {
        NodeState root = tree->nodes.value(tree->root);
        if (root.color != QStringLiteral("#000000")) {
            root.color = QStringLiteral("#000000");
            tree->nodes.insert(root.id, root);
            SnapshotOptions rootFrame;
            rootFrame.operation = QStringLiteral("rb-root");
            rootFrame.colors.insert(root.id, root.color);
            rootFrame.moving.insert(root.id);
            frames.push_back(snapshot(trees, rootFrame));
        }
    }
}

void TreeController::appendSplayFrames(QVector<QVariantMap>& frames, QVector<TreeState>& trees,
                                       int treeId, int nodeId, const QString& operation) const {
    TreeState* tree = nullptr;
    for (TreeState& candidate : trees) {
        if (candidate.id == treeId) {
            tree = &candidate;
            break;
        }
    }
    if (!tree || !tree->nodes.contains(nodeId)) {
        return;
    }

    while (tree->nodes.value(nodeId).parent >= 0) {
        const int parentId = tree->nodes.value(nodeId).parent;
        const int grandId = tree->nodes.value(parentId).parent;
        SnapshotOptions before;
        before.operation = operation;
        before.moving.insert(nodeId);
        before.searching.insert(parentId);
        frames.push_back(snapshot(trees, before));

        if (grandId < 0) {
            if (tree->nodes.value(parentId).left == nodeId) {
                rotateRight(*tree, parentId);
            } else {
                rotateLeft(*tree, parentId);
            }
            SnapshotOptions zig;
            zig.operation = operation;
            zig.moving.insert(nodeId);
            frames.push_back(snapshot(trees, zig));
            continue;
        }

        const bool nodeLeft = tree->nodes.value(parentId).left == nodeId;
        const bool parentLeft = tree->nodes.value(grandId).left == parentId;
        if (nodeLeft == parentLeft) {
            if (nodeLeft) {
                rotateRight(*tree, grandId);
                SnapshotOptions intermediate;
                intermediate.moving.insert(parentId);
                intermediate.operation = operation;
                frames.push_back(snapshot(trees, intermediate));
                rotateRight(*tree, parentId);
            } else {
                rotateLeft(*tree, grandId);
                SnapshotOptions intermediate;
                intermediate.moving.insert(parentId);
                intermediate.operation = operation;
                frames.push_back(snapshot(trees, intermediate));
                rotateLeft(*tree, parentId);
            }
        } else if (nodeLeft) {
            rotateRight(*tree, parentId);
            SnapshotOptions intermediate;
            intermediate.moving.insert(nodeId);
            intermediate.operation = operation;
            frames.push_back(snapshot(trees, intermediate));
            rotateLeft(*tree, grandId);
        } else {
            rotateLeft(*tree, parentId);
            SnapshotOptions intermediate;
            intermediate.moving.insert(nodeId);
            intermediate.operation = operation;
            frames.push_back(snapshot(trees, intermediate));
            rotateRight(*tree, grandId);
        }
        SnapshotOptions second;
        second.operation = operation;
        second.moving.insert(nodeId);
        frames.push_back(snapshot(trees, second));
    }
}

void TreeController::appendFinalFrame(QVector<QVariantMap>& frames, const QVector<TreeState>& trees,
                                      const QString& operation, const QString& pivot) const {
    SnapshotOptions options;
    options.operation = QStringLiteral("complete");
    options.pivot = pivot;
    frames.push_back(snapshot(trees, options));
}

void TreeController::add(int id, const QString& rawKey) {
    const QString key = normalizeKey(rawKey);
    TreeState* target = treeForId(id);
    if (!target) {
        setMessage(QStringLiteral("Дерево не выбрано"));
        return;
    }
    if (key.isEmpty()) {
        setMessage(QStringLiteral("Введите целое число"));
        return;
    }
    if (keysOf(*target).contains(key)) {
        setMessage(QStringLiteral("Ключ уже существует"));
        return;
    }
    if (target->type == "B-tree") {
        editPageKey(id, key, true);
        return;
    }
    const bool autoplay = target->type != "RB";

    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("insert")));
    appendSearchFrames(frames, before, id, key, QStringLiteral("insert"));

    QVector<TreeState> working = before;
    TreeState* workingTree = nullptr;
    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            workingTree = &candidate;
            break;
        }
    }
    const int insertedId = insertNode(*workingTree, key);
    SnapshotOptions appearing;
    appearing.operation = QStringLiteral("insert");
    appearing.appearing.insert(insertedId);
    frames.push_back(snapshot(working, appearing));

    if (workingTree->type == QStringLiteral("AVL")) {
        appendAvlRebalanceFrames(frames, working, id, insertedId, QStringLiteral("avl-insert"));
    } else if (workingTree->type == QStringLiteral("RB")) {
        appendRbFixupFrames(frames, working, id, insertedId, QStringLiteral("rb-insert"));
    }

    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            for (auto iterator = candidate.nodes.begin(); iterator != candidate.nodes.end();
                 ++iterator) {
                iterator.value().color =
                    candidate.type == QStringLiteral("RB")
                        ? (iterator.key() == candidate.root ? QStringLiteral("#000000")
                                                            : iterator.value().color)
                        : iterator.value().color;
            }
            break;
        }
    }
    appendFinalFrame(frames, working, QStringLiteral("insert"));

    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Добавление %1").arg(key), 980, autoplay);
}

void TreeController::remove(int id, const QString& rawKey) {
    const QString key = normalizeKey(rawKey);
    TreeState* target = treeForId(id);
    if (!target) {
        setMessage(QStringLiteral("Дерево не выбрано"));
        return;
    }
    if (target->type == "B-tree") {
        if (keysOf(*target).contains(key)) {
            editPageKey(id, key, false);
        } else {
            setMessage(QStringLiteral("Ключ не найден"));
        }
        return;
    }
    int foundId = -1;
    for (auto iterator = target->nodes.cbegin(); iterator != target->nodes.cend(); ++iterator) {
        if (compareKeys(iterator.value().key, key) == 0) {
            foundId = iterator.key();
            break;
        }
    }
    if (foundId < 0) {
        setMessage(QStringLiteral("Ключ не найден"));
        return;
    }

    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("remove")));
    appendSearchFrames(frames, before, id, key, QStringLiteral("remove"));

    SnapshotOptions removing;
    removing.operation = QStringLiteral("remove");
    removing.removing.insert(foundId);
    frames.push_back(snapshot(before, removing));

    QVector<TreeState> working = before;
    TreeState* workingTree = nullptr;
    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            workingTree = &candidate;
            break;
        }
    }
    const NodeState targetNode = workingTree->nodes.value(foundId);
    if (workingTree->type == QStringLiteral("Splay")) {
        appendSplayFrames(frames, working, id, foundId, QStringLiteral("splay-delete"));

        const NodeState splayedRoot = workingTree->nodes.value(workingTree->root);
        SnapshotOptions removingRoot;
        removingRoot.operation = QStringLiteral("splay-delete");
        removingRoot.phase = QStringLiteral("splay-delete-root");
        removingRoot.removing.insert(foundId);
        frames.push_back(snapshot(working, removingRoot));

        const int leftRoot = splayedRoot.left;
        const int rightRoot = splayedRoot.right;
        const int rightTreeId = m_nextTreeId++;
        const QPointF leftPosition = workingTree->position;
        const QPointF rightPosition = leftPosition + QPointF(900.0, 0.0);
        const auto makePart = [&](int root, int treeId, const QPointF& position) {
            TreeState part = *workingTree;
            part.id = treeId;
            part.position = position;
            part.nodes.clear();
            part.root = root;
            QSet<int> kept;
            collectReachable(*workingTree, root, kept);
            for (const int nodeId : kept) {
                part.nodes.insert(nodeId, workingTree->nodes.value(nodeId));
            }
            for (auto iterator = part.nodes.begin(); iterator != part.nodes.end(); ++iterator) {
                NodeState node = iterator.value();
                if (!part.nodes.contains(node.parent)) {
                    node.parent = -1;
                }
                if (!part.nodes.contains(node.left)) {
                    node.left = -1;
                }
                if (!part.nodes.contains(node.right)) {
                    node.right = -1;
                }
                iterator.value() = node;
            }
            if (part.root >= 0 && part.nodes.contains(part.root)) {
                part.nodes[part.root].parent = -1;
            }
            return part;
        };

        TreeState leftTree = makePart(leftRoot, id, leftPosition);
        TreeState rightTree = makePart(rightRoot, rightTreeId, rightPosition);
        QVector<TreeState> separated;
        for (const TreeState& candidate : before) {
            if (candidate.id != id) {
                separated.push_back(candidate);
            }
        }
        if (leftTree.root >= 0) {
            separated.push_back(leftTree);
        }
        if (rightTree.root >= 0) {
            separated.push_back(rightTree);
        }

        SnapshotOptions splitStage;
        splitStage.operation = QStringLiteral("splay-delete");
        splitStage.phase = QStringLiteral("splay-delete-split");
        if (leftTree.root >= 0) {
            splitStage.searching.insert(leftTree.root);
        }
        if (rightTree.root >= 0) {
            splitStage.searching.insert(rightTree.root);
        }
        frames.push_back(snapshot(separated, splitStage));

        if (leftTree.root >= 0) {
            const int maximumLeft = subtreeMaximum(leftTree, leftTree.root);
            appendSplayFrames(frames, separated, id, maximumLeft, QStringLiteral("splay-delete"));
            for (const TreeState& candidate : separated) {
                if (candidate.id == id) {
                    leftTree = candidate;
                } else if (candidate.id == rightTreeId) {
                    rightTree = candidate;
                }
            }
        }

        TreeState merged = leftTree;
        merged.id = id;
        merged.position = leftPosition;
        if (merged.root >= 0 && rightTree.root >= 0) {
            merged.nodes[merged.root].right = rightTree.root;
            merged.nodes[rightTree.root].parent = merged.root;
            merged.nodes.insert(rightTree.nodes);
        } else if (merged.root < 0) {
            merged = rightTree;
            merged.id = id;
            merged.position = leftPosition;
        }
        SnapshotOptions joined;
        joined.operation = QStringLiteral("splay-delete");
        joined.phase = QStringLiteral("splay-delete-join");
        if (merged.root >= 0) {
            joined.moving.insert(merged.root);
        }
        QVector<TreeState> joinedStage;
        for (const TreeState& candidate : before) {
            if (candidate.id != id) {
                joinedStage.push_back(candidate);
            }
        }
        joinedStage.push_back(merged);
        frames.push_back(snapshot(joinedStage, joined));

        QVector<TreeState> finalWorking = before;
        for (TreeState& candidate : finalWorking) {
            if (candidate.id == id) {
                candidate = merged;
                break;
            }
        }
        appendFinalFrame(frames, finalWorking, QStringLiteral("remove"));
        m_treeStates = finalWorking;
        refreshTreesVariant();
        emit treesChanged();
        m_operationPrimaryTreeId = id;
        m_operationSecondaryTreeId = rightTreeId;
        emit operationTreesChanged();
        beginAnimation(frames, QStringLiteral("Удаление %1").arg(key), 1000);
        return;
    }
    if (workingTree->type == QStringLiteral("Treap")) {
        const auto treapFrame = [&](const QString& phase, int left = -1, int right = -1,
                                    bool moving = false) {
            SnapshotOptions options;
            options.operation = QStringLiteral("treap-delete");
            options.phase = phase;
            if (left >= 0) {
                options.searching.insert(left);
            }
            if (right >= 0) {
                options.searching.insert(right);
            }
            if (moving) {
                if (left >= 0) {
                    options.moving.insert(left);
                }
                if (right >= 0) {
                    options.moving.insert(right);
                }
            }
            frames.push_back(snapshot(working, options));
        };
        const std::function<int(int, int)> mergeAnimated = [&](int left, int right) -> int {
            if (left < 0) {
                return right;
            }
            if (right < 0) {
                return left;
            }
            treapFrame(QStringLiteral("treap-delete-compare"), left, right);
            if (higherPriority(workingTree->nodes.value(left), workingTree->nodes.value(right))) {
                treapFrame(QStringLiteral("treap-delete-cut"), left, right, true);
                const int child = mergeAnimated(workingTree->nodes.value(left).right, right);
                workingTree->nodes[left].right = child;
                if (child >= 0) {
                    workingTree->nodes[child].parent = left;
                }
                treapFrame(QStringLiteral("treap-delete-rewire"), left, child, true);
                return left;
            }
            treapFrame(QStringLiteral("treap-delete-cut"), left, right, true);
            const int child = mergeAnimated(left, workingTree->nodes.value(right).left);
            workingTree->nodes[right].left = child;
            if (child >= 0) {
                workingTree->nodes[child].parent = right;
            }
            treapFrame(QStringLiteral("treap-delete-rewire"), child, right, true);
            return right;
        };

        const int mergedChild = mergeAnimated(targetNode.left, targetNode.right);
        SnapshotOptions removingTreap;
        removingTreap.operation = QStringLiteral("treap-delete");
        removingTreap.phase = QStringLiteral("treap-delete-remove");
        removingTreap.removing.insert(foundId);
        frames.push_back(snapshot(working, removingTreap));
        setParentLink(*workingTree, targetNode.parent, foundId, mergedChild);
        workingTree->nodes.remove(foundId);
        if (mergedChild >= 0) {
            workingTree->nodes[mergedChild].parent = targetNode.parent;
        }
        treapFrame(QStringLiteral("treap-delete-settle"), mergedChild, -1, true);
        appendFinalFrame(frames, working, QStringLiteral("remove"));
        m_treeStates = working;
        refreshTreesVariant();
        emit treesChanged();
        beginAnimation(frames, QStringLiteral("Удаление %1").arg(key), 1000);
        return;
    }
    if (workingTree->type == QStringLiteral("RB")) {
        const auto rbFrame = [&](const QString& phase, int focus = -1) {
            SnapshotOptions options;
            options.operation = phase;
            if (focus >= 0) {
                options.searching.insert(focus);
            }
            frames.push_back(snapshot(working, options));
        };
        const auto setColor = [&](int nodeId, const QString& color) {
            if (nodeId >= 0 && workingTree->nodes.contains(nodeId)) {
                NodeState node = workingTree->nodes.value(nodeId);
                node.color = color;
                workingTree->nodes.insert(nodeId, node);
            }
        };
        const auto black = [&](int nodeId) {
            return nodeId < 0 || !workingTree->nodes.contains(nodeId) ||
                   !isRed(*workingTree, nodeId);
        };
        const auto transplant = [&](int from, int to) {
            const int parent = workingTree->nodes.value(from).parent;
            if (parent < 0) {
                workingTree->root = to;
            } else if (workingTree->nodes.value(parent).left == from) {
                workingTree->nodes[parent].left = to;
            } else {
                workingTree->nodes[parent].right = to;
            }
            if (to >= 0 && workingTree->nodes.contains(to)) {
                workingTree->nodes[to].parent = parent;
            }
        };

        int z = foundId;
        int y = z;
        QString originalColor = workingTree->nodes.value(y).color;
        int x = -1;
        int xParent = -1;
        if (workingTree->nodes.value(z).left < 0) {
            x = workingTree->nodes.value(z).right;
            xParent = workingTree->nodes.value(z).parent;
            rbFrame(QStringLiteral("rb-delete-replacement"), z);
            transplant(z, x);
        } else if (workingTree->nodes.value(z).right < 0) {
            x = workingTree->nodes.value(z).left;
            xParent = workingTree->nodes.value(z).parent;
            rbFrame(QStringLiteral("rb-delete-replacement"), z);
            transplant(z, x);
        } else {
            y = subtreeMinimum(*workingTree, workingTree->nodes.value(z).right);
            originalColor = workingTree->nodes.value(y).color;
            x = workingTree->nodes.value(y).right;
            rbFrame(QStringLiteral("rb-delete-replacement"), y);
            if (workingTree->nodes.value(y).parent == z) {
                xParent = y;
                if (x >= 0 && workingTree->nodes.contains(x)) {
                    workingTree->nodes[x].parent = y;
                }
            } else {
                xParent = workingTree->nodes.value(y).parent;
                transplant(y, x);
                workingTree->nodes[y].right = workingTree->nodes.value(z).right;
                if (workingTree->nodes[y].right >= 0) {
                    workingTree->nodes[workingTree->nodes[y].right].parent = y;
                }
            }
            transplant(z, y);
            workingTree->nodes[y].left = workingTree->nodes.value(z).left;
            if (workingTree->nodes[y].left >= 0) {
                workingTree->nodes[workingTree->nodes[y].left].parent = y;
            }
            workingTree->nodes[y].color = workingTree->nodes.value(z).color;
        }
        workingTree->nodes.remove(z);
        rbFrame(QStringLiteral("rb-delete-remove"), y);

        if (originalColor == QStringLiteral("#000000")) {
            rbFrame(QStringLiteral("rb-delete-double-black"), x >= 0 ? x : xParent);
            while (x != workingTree->root && black(x)) {
                if (xParent < 0 || !workingTree->nodes.contains(xParent)) {
                    break;
                }
                const bool isLeft = workingTree->nodes.value(xParent).left == x;
                int sibling = isLeft ? workingTree->nodes.value(xParent).right
                                     : workingTree->nodes.value(xParent).left;
                if (isRed(*workingTree, sibling)) {
                    setColor(sibling, QStringLiteral("#000000"));
                    setColor(xParent, QStringLiteral("#e98b91"));
                    rbFrame(QStringLiteral("rb-delete-recolor"), sibling);
                    if (isLeft) {
                        rotateLeft(*workingTree, xParent);
                    } else {
                        rotateRight(*workingTree, xParent);
                    }
                    rbFrame(isLeft ? QStringLiteral("rb-delete-left-rotate")
                                   : QStringLiteral("rb-delete-right-rotate"),
                            xParent);
                    sibling = isLeft ? workingTree->nodes.value(xParent).right
                                     : workingTree->nodes.value(xParent).left;
                }
                const int siblingLeft = sibling >= 0 ? workingTree->nodes.value(sibling).left : -1;
                const int siblingRight =
                    sibling >= 0 ? workingTree->nodes.value(sibling).right : -1;
                if (black(siblingLeft) && black(siblingRight)) {
                    setColor(sibling, QStringLiteral("#e98b91"));
                    rbFrame(QStringLiteral("rb-delete-recolor"), sibling >= 0 ? sibling : xParent);
                    x = xParent;
                    xParent = workingTree->nodes.value(x).parent;
                } else if (isLeft) {
                    if (black(siblingRight)) {
                        setColor(siblingLeft, QStringLiteral("#000000"));
                        setColor(sibling, QStringLiteral("#e98b91"));
                        rbFrame(QStringLiteral("rb-delete-recolor"), sibling);
                        if (sibling >= 0) {
                            rotateRight(*workingTree, sibling);
                        }
                        rbFrame(QStringLiteral("rb-delete-right-rotate"), sibling);
                        sibling = workingTree->nodes.value(xParent).right;
                    }
                    if (sibling >= 0) {
                        workingTree->nodes[sibling].color = workingTree->nodes.value(xParent).color;
                    }
                    setColor(xParent, QStringLiteral("#000000"));
                    const int far = sibling >= 0 ? workingTree->nodes.value(sibling).right : -1;
                    setColor(far, QStringLiteral("#000000"));
                    rbFrame(QStringLiteral("rb-delete-recolor"), xParent);
                    rotateLeft(*workingTree, xParent);
                    rbFrame(QStringLiteral("rb-delete-left-rotate"), xParent);
                    x = workingTree->root;
                    xParent = -1;
                } else {
                    if (black(siblingLeft)) {
                        setColor(siblingRight, QStringLiteral("#000000"));
                        setColor(sibling, QStringLiteral("#e98b91"));
                        rbFrame(QStringLiteral("rb-delete-recolor"), sibling);
                        if (sibling >= 0) {
                            rotateLeft(*workingTree, sibling);
                        }
                        rbFrame(QStringLiteral("rb-delete-left-rotate"), sibling);
                        sibling = workingTree->nodes.value(xParent).left;
                    }
                    if (sibling >= 0) {
                        workingTree->nodes[sibling].color = workingTree->nodes.value(xParent).color;
                    }
                    setColor(xParent, QStringLiteral("#000000"));
                    const int far = sibling >= 0 ? workingTree->nodes.value(sibling).left : -1;
                    setColor(far, QStringLiteral("#000000"));
                    rbFrame(QStringLiteral("rb-delete-recolor"), xParent);
                    rotateRight(*workingTree, xParent);
                    rbFrame(QStringLiteral("rb-delete-right-rotate"), xParent);
                    x = workingTree->root;
                    xParent = -1;
                }
            }
            setColor(x, QStringLiteral("#000000"));
            rbFrame(QStringLiteral("rb-delete-settle"), x);
        }
        if (workingTree->root >= 0) {
            setColor(workingTree->root, QStringLiteral("#000000"));
        }
        if (!rbInvariantValid(*workingTree)) {
            rbFrame(QStringLiteral("rb-delete-rebuild"), workingTree->root);
            rebuildRb(*workingTree);
            rbFrame(QStringLiteral("rb-delete-settle"), workingTree->root);
        }
        QVector<TreeState> finalWorking = working;
        appendFinalFrame(frames, finalWorking, QStringLiteral("remove"));
        m_treeStates = finalWorking;
        refreshTreesVariant();
        emit treesChanged();
        beginAnimation(frames, QStringLiteral("Удаление %1").arg(key), 1000);
        return;
    }
    if (workingTree->type != "Treap" && targetNode.left >= 0 && targetNode.right >= 0) {
        const int replacementId = subtreeMinimum(*workingTree, targetNode.right);
        SnapshotOptions replacement;
        replacement.operation = QStringLiteral("remove-replacement");
        replacement.moving.insert(replacementId);
        replacement.searching.insert(foundId);
        frames.push_back(snapshot(working, replacement));
    }
    if (workingTree->type == "Treap") {
        const int child = mergeRoots(*workingTree, targetNode.left, targetNode.right);
        setParentLink(*workingTree, targetNode.parent, foundId, child);
        workingTree->nodes.remove(foundId);
    } else {
        int start = targetNode.parent;
        if (targetNode.left >= 0 && targetNode.right >= 0) {
            const int successor = subtreeMinimum(*workingTree, targetNode.right);
            start = workingTree->nodes.value(successor).parent;
            if (start == foundId) {
                start = successor;
            }
        }
        removeNode(*workingTree, foundId);
        if (workingTree->type == "AVL") {
            appendAvlRebalanceFrames(frames, working, id, start, "avl-delete");
        }
    }
    if (workingTree->type == QStringLiteral("RB") && !rbInvariantValid(*workingTree)) {
        rebuildRb(*workingTree);
    }
    if (workingTree->type == QStringLiteral("RB") && workingTree->root >= 0) {
        NodeState root = workingTree->nodes.value(workingTree->root);
        if (root.color != QStringLiteral("#000000")) {
            root.color = QStringLiteral("#000000");
            workingTree->nodes.insert(root.id, root);
            SnapshotOptions recolor;
            recolor.operation = QStringLiteral("rb-delete-recolor");
            recolor.colors.insert(root.id, root.color);
            frames.push_back(snapshot(working, recolor));
        }
    }
    appendFinalFrame(frames, working, QStringLiteral("remove"));
    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Удаление %1").arg(key));
}

void TreeController::split(int id, const QString& rawKey) {
    const QString pivot = normalizeKey(rawKey);
    const TreeState* source = treeForId(id);
    if (!source || source->type != QStringLiteral("Treap")) {
        setMessage(QStringLiteral("Split доступен только для Treap"));
        return;
    }
    if (pivot.isEmpty()) {
        setMessage(QStringLiteral("Введите целое число"));
        return;
    }

    settleCurrentAnimation();
    const int rightId = m_nextTreeId++;
    m_operationPrimaryTreeId = id;
    m_operationSecondaryTreeId = rightId;
    emit operationTreesChanged();
    TreeState leftTree = *source;
    auto [leftRoot, rightRoot] = splitRoot(leftTree, source->root, pivot);
    leftTree.root = leftRoot;
    TreeState rightTree;
    rightTree.id = rightId;
    rightTree.type = source->type;
    rightTree.root = rightRoot;
    QSet<int> rightNodes;
    collectReachable(leftTree, rightRoot, rightNodes);
    for (int nodeId : rightNodes) {
        rightTree.nodes.insert(nodeId, leftTree.nodes.take(nodeId));
    }
    qreal leftTreeMaxX = leftTree.position.x() + 150.0;
    const QVariantList leftTreeLayout =
        snapshot(QVector<TreeState>{leftTree}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : leftTreeLayout) {
        leftTreeMaxX = std::max(leftTreeMaxX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    rightTree.position = source->position;
    qreal rightTreeMinX = rightTree.position.x() + 150.0;
    const QVariantList rightTreeLayout =
        snapshot(QVector<TreeState>{rightTree}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : rightTreeLayout) {
        rightTreeMinX =
            std::min(rightTreeMinX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    const qreal splitTreeGap = std::max<qreal>(900.0, leftTreeMaxX + 320.0 - rightTreeMinX);
    rightTree.position = source->position + QPointF(splitTreeGap, 0);

    QVector<TreeState> before = m_treeStates;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("split"), pivot));

    QVector<TreeState> separated = before;
    for (TreeState& candidate : separated) {
        if (candidate.id == id) {
            candidate = leftTree;
        }
    }
    separated.push_back(rightTree);
    QHash<int, QPointF> splitTargetPositions;
    const QVariantList separatedNodes = snapshot(separated).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : separatedNodes) {
        const QVariantMap node = value.toMap();
        splitTargetPositions.insert(node.value(QStringLiteral("nodeId")).toInt(),
                                    QPointF(node.value(QStringLiteral("x")).toDouble(),
                                            node.value(QStringLiteral("y")).toDouble()));
    }
    TreeState working = *source;
    const auto appendSplitPhase = [&](int focus, const QString& phase, bool hideEdges = false) {
        SnapshotOptions options;
        options.operation = QStringLiteral("split");
        options.phase = phase;
        options.pivot = pivot;
        options.hideEdges = hideEdges;
        if (focus >= 0) {
            options.searching.insert(focus);
            if (phase == QStringLiteral("split-rewire")) {
                options.moving.insert(focus);
            }
        }
        for (auto iterator = working.nodes.cbegin(); iterator != working.nodes.cend(); ++iterator) {
            if (iterator.key() == focus) {
                continue;
            }
            options.colors.insert(iterator.key(), compareKeys(iterator.value().key, pivot) < 0
                                                      ? QStringLiteral("#5f8fd3")
                                                      : QStringLiteral("#d58b3b"));
            if (phase == QStringLiteral("split-rewire") &&
                splitTargetPositions.contains(iterator.key())) {
                options.positions.insert(iterator.key(),
                                         splitTargetPositions.value(iterator.key()));
            }
        }
        if (phase == QStringLiteral("split-rewire") && splitTargetPositions.contains(focus)) {
            options.positions.insert(focus, splitTargetPositions.value(focus));
        }
        QVector<TreeState> stage;
        if (phase == QStringLiteral("split-rewire")) {
            stage = separated;
        } else {
            stage = before;
            for (TreeState& candidate : stage) {
                if (candidate.id == id) {
                    candidate = working;
                }
            }
        }
        frames.push_back(snapshot(stage, options));
    };
    const std::function<std::pair<int, int>(int)> splitAnimated =
        [&](int root) -> std::pair<int, int> {
        if (root < 0 || !source->nodes.contains(root)) {
            return {-1, -1};
        }
        const NodeState node = working.nodes.value(root);
        appendSplitPhase(root, QStringLiteral("split-compare"));
        if (compareKeys(node.key, pivot) < 0) {
            appendSplitPhase(node.right, QStringLiteral("split-descend-right"));
            const auto result = splitAnimated(node.right);
            NodeState current = working.nodes.value(root);
            current.right = result.first;
            working.nodes.insert(root, current);
            if (result.first >= 0) {
                working.nodes[result.first].parent = root;
            }
            appendSplitPhase(root, QStringLiteral("split-rewire"));
            return {root, result.second};
        }
        appendSplitPhase(node.left, QStringLiteral("split-descend-left"));
        const auto result = splitAnimated(node.left);
        NodeState current = working.nodes.value(root);
        current.left = result.second;
        working.nodes.insert(root, current);
        if (result.second >= 0) {
            working.nodes[result.second].parent = root;
        }
        appendSplitPhase(root, QStringLiteral("split-rewire"));
        return {result.first, root};
    };
    splitAnimated(working.root);

    SnapshotOptions complete;
    complete.operation = QStringLiteral("complete");
    complete.phase = QStringLiteral("split-settle");
    complete.pivot = pivot;
    frames.push_back(snapshot(separated, complete));

    QVector<TreeState> finalTrees;
    for (const TreeState& candidate : m_treeStates) {
        if (candidate.id != id) {
            finalTrees.push_back(candidate);
        }
    }
    finalTrees.push_back(leftTree);
    finalTrees.push_back(rightTree);
    std::sort(finalTrees.begin(), finalTrees.end(),
              [](const TreeState& left, const TreeState& right) { return left.id < right.id; });
    m_treeStates = finalTrees;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Split по %1").arg(pivot), 1050);
}

void TreeController::merge(int leftId, int rightId) {
    const TreeState* leftSource = treeForId(leftId);
    const TreeState* rightSource = treeForId(rightId);
    if (!leftSource || !rightSource || leftId == rightId ||
        leftSource->type != QStringLiteral("Treap") ||
        rightSource->type != QStringLiteral("Treap")) {
        setMessage(QStringLiteral("Merge доступен только для двух Treap"));
        return;
    }
    TreeState merged = *leftSource;
    int lo = leftSource->root;
    int hi = rightSource->root;
    if (lo >= 0 && hi >= 0) {
        if (compareKeys(leftSource->nodes.value(subtreeMaximum(*leftSource, lo)).key,
                        rightSource->nodes.value(subtreeMinimum(*rightSource, hi)).key) >= 0) {
            if (compareKeys(rightSource->nodes.value(subtreeMaximum(*rightSource, hi)).key,
                            leftSource->nodes.value(subtreeMinimum(*leftSource, lo)).key) >= 0) {
                setMessage(QStringLiteral("Диапазоны ключей пересекаются"));
                return;
            }
            std::swap(lo, hi);
        }
    }
    settleCurrentAnimation();
    m_operationPrimaryTreeId = leftId;
    m_operationSecondaryTreeId = rightId;
    emit operationTreesChanged();
    merged.nodes.insert(rightSource->nodes);
    merged.root = lo;
    if (merged.root >= 0) {
        merged.nodes[merged.root].parent = -1;
    }

    QVector<TreeState> before = m_treeStates;
    const QPointF mergeLeftPosition = leftSource->position;
    qreal leftTreeMaxX = leftSource->position.x() + 150.0;
    const QVariantList leftTreeLayout =
        snapshot(QVector<TreeState>{*leftSource}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : leftTreeLayout) {
        leftTreeMaxX = std::max(leftTreeMaxX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    TreeState measuredRight = *rightSource;
    measuredRight.position = mergeLeftPosition;
    qreal rightTreeMinX = mergeLeftPosition.x() + 150.0;
    const QVariantList rightTreeLayout =
        snapshot(QVector<TreeState>{measuredRight}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : rightTreeLayout) {
        rightTreeMinX =
            std::min(rightTreeMinX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    const qreal mergeTreeGap = std::max<qreal>(900.0, leftTreeMaxX + 320.0 - rightTreeMinX);
    const QPointF mergeRightPosition = mergeLeftPosition + QPointF(mergeTreeGap, 0);
    QVector<TreeState> mergeBefore = before;
    for (TreeState& candidate : mergeBefore) {
        if (candidate.id == leftId) {
            candidate.position = mergeLeftPosition;
        } else if (candidate.id == rightId) {
            candidate.position = mergeRightPosition;
        }
    }
    QVector<QVariantMap> frames;
    SnapshotOptions roots;
    roots.operation = QStringLiteral("merge");
    roots.phase = QStringLiteral("merge-start");
    roots.searching.insert(leftSource->root);
    roots.searching.insert(rightSource->root);
    frames.push_back(snapshot(mergeBefore, roots));

    QSet<int> allNodes;
    for (const NodeState& node : merged.nodes) {
        allNodes.insert(node.id);
    }
    const auto partialTree = [](const TreeState& sourceTree, const QSet<int>& kept, int treeId,
                                const QPointF& position) {
        TreeState result = sourceTree;
        result.id = treeId;
        result.position = position;
        result.nodes.clear();
        result.root = -1;
        for (const int nodeId : kept) {
            if (sourceTree.nodes.contains(nodeId)) {
                result.nodes.insert(nodeId, sourceTree.nodes.value(nodeId));
            }
        }
        for (auto iterator = result.nodes.begin(); iterator != result.nodes.end(); ++iterator) {
            NodeState node = iterator.value();
            if (!result.nodes.contains(node.parent)) {
                node.parent = -1;
            }
            if (!result.nodes.contains(node.left)) {
                node.left = -1;
            }
            if (!result.nodes.contains(node.right)) {
                node.right = -1;
            }
            iterator.value() = node;
            if (result.root < 0 && node.parent < 0) {
                result.root = node.id;
            }
        }
        return result;
    };
    const auto appendMergeStep = [&](int focusLeft, int focusRight, const QString& phase,
                                     const QSet<int>& assembled, const TreeState& state) {
        SnapshotOptions compare;
        compare.operation = QStringLiteral("merge");
        compare.phase = phase;
        if (focusLeft >= 0) {
            compare.searching.insert(focusLeft);
        }
        if (focusRight >= 0) {
            compare.searching.insert(focusRight);
        }
        if (phase == QStringLiteral("merge-cut")) {
            if (focusLeft >= 0) {
                compare.moving.insert(focusLeft);
            }
            if (focusRight >= 0) {
                compare.moving.insert(focusRight);
            }
        }
        for (auto iterator = state.nodes.cbegin(); iterator != state.nodes.cend(); ++iterator) {
            if (iterator.key() == focusLeft || iterator.key() == focusRight) {
                continue;
            }
            compare.colors.insert(iterator.key(), leftSource->nodes.contains(iterator.key())
                                                      ? QStringLiteral("#5f8fd3")
                                                      : QStringLiteral("#9a80d0"));
        }
        QSet<int> leftPart;
        QSet<int> rightPart;
        if (phase == QStringLiteral("merge-rewire")) {
            leftPart = assembled;
            rightPart = allNodes;
            for (const int nodeId : assembled) {
                rightPart.remove(nodeId);
            }
        } else {
            if (focusLeft >= 0) {
                collectReachable(state, focusLeft, leftPart);
            }
            if (focusRight >= 0) {
                collectReachable(state, focusRight, rightPart);
            }
        }
        QVector<TreeState> stage;
        for (const TreeState& candidate : mergeBefore) {
            if (candidate.id == leftId) {
                if (!leftPart.isEmpty()) {
                    stage.push_back(partialTree(state, leftPart, leftId, mergeLeftPosition));
                }
            } else if (candidate.id == rightId) {
                if (!rightPart.isEmpty()) {
                    stage.push_back(partialTree(state, rightPart, rightId, mergeRightPosition));
                }
            } else {
                stage.push_back(candidate);
            }
        }
        frames.push_back(snapshot(stage, compare));
    };
    TreeState working = merged;
    const std::function<int(int, int)> mergeAnimated = [&](int leftRoot, int rightRoot) -> int {
        if (leftRoot < 0) {
            return rightRoot;
        }
        if (rightRoot < 0) {
            return leftRoot;
        }
        appendMergeStep(leftRoot, rightRoot, QStringLiteral("merge-compare"), {}, working);
        if (higherPriority(working.nodes.value(leftRoot), working.nodes.value(rightRoot))) {
            appendMergeStep(leftRoot, rightRoot, QStringLiteral("merge-cut"), {}, working);
            const int child = mergeAnimated(working.nodes.value(leftRoot).right, rightRoot);
            working.nodes[leftRoot].right = child;
            if (child >= 0) {
                working.nodes[child].parent = leftRoot;
            }
            QSet<int> assembled;
            collectReachable(working, leftRoot, assembled);
            appendMergeStep(leftRoot, rightRoot, QStringLiteral("merge-rewire"), assembled,
                            working);
            return leftRoot;
        }
        appendMergeStep(leftRoot, rightRoot, QStringLiteral("merge-cut"), {}, working);
        const int child = mergeAnimated(leftRoot, working.nodes.value(rightRoot).left);
        working.nodes[rightRoot].left = child;
        if (child >= 0) {
            working.nodes[child].parent = rightRoot;
        }
        QSet<int> assembled;
        collectReachable(working, rightRoot, assembled);
        appendMergeStep(leftRoot, rightRoot, QStringLiteral("merge-rewire"), assembled, working);
        return rightRoot;
    };
    const int mergedRoot = mergeAnimated(lo, hi);
    working.root = mergedRoot;
    if (mergedRoot >= 0) {
        working.nodes[mergedRoot].parent = -1;
    }
    merged = working;

    QVector<TreeState> finalWithBoth;
    for (const TreeState& candidate : before) {
        if (candidate.id == leftId) {
            finalWithBoth.push_back(merged);
        } else if (candidate.id != rightId) {
            finalWithBoth.push_back(candidate);
        }
    }
    SnapshotOptions complete;
    complete.operation = QStringLiteral("complete");
    complete.phase = QStringLiteral("merge-settle");
    frames.push_back(snapshot(finalWithBoth, complete));

    QVector<TreeState> finalTrees;
    for (const TreeState& candidate : m_treeStates) {
        if (candidate.id == leftId) {
            finalTrees.push_back(merged);
        } else if (candidate.id != rightId) {
            finalTrees.push_back(candidate);
        }
    }
    m_treeStates = finalTrees;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Merge деревьев"), 1050);
}

void TreeController::splay(int id, const QString& rawKey) {
    const QString key = normalizeKey(rawKey);
    TreeState* target = treeForId(id);
    if (!target || target->type != QStringLiteral("Splay")) {
        setMessage(QStringLiteral("Splay доступен только для Splay"));
        return;
    }
    if (key.isEmpty()) {
        setMessage(QStringLiteral("Введите целое число"));
        return;
    }

    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("splay")));
    appendSearchFrames(frames, before, id, key, QStringLiteral("splay"));

    QVector<TreeState> working = before;
    TreeState* workingTree = nullptr;
    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            workingTree = &candidate;
        }
    }
    int nodeId = -1;
    for (auto iterator = workingTree->nodes.cbegin(); iterator != workingTree->nodes.cend();
         ++iterator) {
        if (compareKeys(iterator.value().key, key) == 0) {
            nodeId = iterator.key();
        }
    }
    if (nodeId < 0) {
        nodeId = insertNode(*workingTree, key);
    }
    appendSplayFrames(frames, working, id, nodeId, QStringLiteral("splay"));
    appendFinalFrame(frames, working, QStringLiteral("splay"), key);

    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Splay %1").arg(key), 1000);
}

void TreeController::rotate(int id, const QString& rawKey, const QString& direction) {
    const QString key = normalizeKey(rawKey);
    TreeState* target = treeForId(id);
    if (!target ||
        (target->type != QStringLiteral("AVL") && target->type != QStringLiteral("RB"))) {
        setMessage(QStringLiteral("Повороты доступны для AVL и RB"));
        return;
    }
    int nodeId = -1;
    for (auto iterator = target->nodes.cbegin(); iterator != target->nodes.cend(); ++iterator) {
        if (compareKeys(iterator.value().key, key) == 0) {
            nodeId = iterator.key();
        }
    }
    if (nodeId < 0) {
        setMessage(QStringLiteral("Вершина не найдена"));
        return;
    }

    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("rotation"), key));
    SnapshotOptions selected;
    selected.operation = QStringLiteral("rotation");
    selected.searching.insert(nodeId);
    frames.push_back(snapshot(before, selected));
    QVector<TreeState> working = before;
    TreeState* workingTree = nullptr;
    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            workingTree = &candidate;
        }
    }
    const int newRoot = direction == QStringLiteral("left") ? rotateLeft(*workingTree, nodeId)
                                                            : rotateRight(*workingTree, nodeId);
    if (newRoot == nodeId) {
        setMessage(QStringLiteral("У вершины нет подходящего ребёнка для поворота"));
        return;
    }
    SnapshotOptions moving;
    moving.operation = QStringLiteral("rotation");
    moving.moving.insert(nodeId);
    moving.moving.insert(newRoot);
    frames.push_back(snapshot(working, moving));
    appendFinalFrame(frames, working, QStringLiteral("rotation"), key);
    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Поворот вокруг %1").arg(key), 1050);
}

void TreeController::balance(int id) {
    const TreeState* target = treeForId(id);
    if (!target) {
        setMessage(QStringLiteral("Дерево не выбрано"));
        return;
    }
    if (target->nodes.size() < 2) {
        setMessage(QStringLiteral("Недостаточно вершин для балансировки"));
        return;
    }

    const QString type = target->type;
    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<TreeState> working = before;
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(before, QStringLiteral("balance")));

    if (target->type == QStringLiteral("AVL")) {
        QVector<int> order;
        collectInOrder(*target, target->root, order);
        for (const int nodeId : order) {
            SnapshotOptions check;
            check.operation = QStringLiteral("avl-balance");
            check.searching.insert(nodeId);
            frames.push_back(snapshot(working, check));
            appendAvlRebalanceFrames(frames, working, id, nodeId, QStringLiteral("avl-balance"));
        }
    } else if (target->type == QStringLiteral("RB")) {
        TreeState* tree = nullptr;
        for (TreeState& candidate : working) {
            if (candidate.id == id) {
                tree = &candidate;
            }
        }
        if (tree && tree->root >= 0 && !rbInvariantValid(*tree)) {
            QVector<NodeState> ordered;
            ordered.reserve(tree->nodes.size());
            for (const NodeState& node : tree->nodes) {
                ordered.push_back(node);
            }
            std::sort(ordered.begin(), ordered.end(),
                      [](const NodeState& left, const NodeState& right) {
                          return TreeController::compareKeys(left.key, right.key) < 0;
                      });
            tree->root = -1;
            tree->nodes.clear();
            for (NodeState node : ordered) {
                node.parent = -1;
                node.left = -1;
                node.right = -1;
                node.color = QStringLiteral("#e98b91");
                const int insertedId = insertExistingNode(*tree, node);
                SnapshotOptions appearing;
                appearing.operation = QStringLiteral("rb-insert");
                appearing.appearing.insert(insertedId);
                frames.push_back(snapshot(working, appearing));
                appendRbFixupFrames(frames, working, id, insertedId, QStringLiteral("rb-insert"));
            }
        }
    } else if (target->type == QStringLiteral("Splay")) {
        QVector<int> order;
        collectInOrder(*target, target->root, order);
        if (!order.isEmpty()) {
            appendSplayFrames(frames, working, id, order.back(), QStringLiteral("splay-balance"));
        }
    } else {
        setMessage(QStringLiteral("Балансировка доступна для AVL, RB и Splay"));
        return;
    }
    appendFinalFrame(frames, working, QStringLiteral("balance"));
    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Балансировка %1").arg(type), 1050);
}

void TreeController::insertRandom(int id, int count, const QString& minimum,
                                  const QString& maximum) {
    if (count <= 0) {
        setMessage(QStringLiteral("Количество ключей должно быть положительным"));
        return;
    }
    bool lowOk = false;
    bool highOk = false;
    quint64 low = minimum.toULongLong(&lowOk);
    quint64 high = maximum.toULongLong(&highOk);
    if (!lowOk || !highOk) {
        setMessage(QStringLiteral("Диапазон случайных ключей некорректен"));
        return;
    }
    if (high < low) {
        std::swap(low, high);
    }

    TreeState* target = treeForId(id);
    if (!target) {
        setMessage(QStringLiteral("Дерево не выбрано"));
        return;
    }
    QVector<QString> values;
    QSet<QString> used;
    for (const QString& key : keysOf(*target)) {
        used.insert(key);
    }
    const quint64 span = high - low;
    int attempts = 0;
    while (values.size() < count && attempts++ < count * 200) {
        const quint64 value = span == std::numeric_limits<quint64>::max()
                                  ? QRandomGenerator::global()->generate64()
                                  : low + QRandomGenerator::global()->bounded(span + 1);
        const QString key = QString::number(value);
        if (!used.contains(key)) {
            used.insert(key);
            values.push_back(key);
        }
    }
    if (values.isEmpty()) {
        setMessage(QStringLiteral("В заданном диапазоне нет новых ключей"));
        return;
    }

    settleCurrentAnimation();
    QVector<TreeState> before = m_treeStates;
    QVector<TreeState> working = before;
    TreeState* workingTree = nullptr;
    for (TreeState& candidate : working) {
        if (candidate.id == id) {
            workingTree = &candidate;
            break;
        }
    }
    QVector<QVariantMap> frames{stableSnapshot(before, "batch-insert")};
    // Detailed per-key frames are useful for interactive batches, but they grow
    // quadratically because every frame contains the complete drawing. Large
    // requests use the same balanced insertion logic with sparse checkpoints.
    const bool detailedAnimation = values.size() <= 24;
    const bool manual =
        detailedAnimation && (workingTree->type == "RB" || workingTree->type == "AVL");
    const int checkpointCount = values.size() > 80 ? 24 : 8;
    const int batch =
        std::max(1, static_cast<int>((values.size() + checkpointCount - 1) / checkpointCount));
    for (int i = 0; i < values.size(); ++i) {
        if (manual) {
            appendSearchFrames(frames, working, id, values[i], "insert");
            const int inserted = insertNode(*workingTree, values[i]);
            SnapshotOptions appearing;
            appearing.operation = "insert";
            appearing.appearing.insert(inserted);
            frames.append(snapshot(working, appearing));
            if (workingTree->type == "RB") {
                appendRbFixupFrames(frames, working, id, inserted, "rb-insert");
            } else {
                appendAvlRebalanceFrames(frames, working, id, inserted, "avl-insert");
                SnapshotOptions settled;
                settled.operation = "avl-insert";
                frames.append(snapshot(working, settled));
            }
        } else {
            insertBalanced(*workingTree, values[i]);
            if ((i + 1) % batch == 0) {
                frames.append(stableSnapshot(working, "batch-insert"));
            }
        }
    }
    appendFinalFrame(frames, working, QStringLiteral("batch-insert"));
    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Вставка %1 ключей").arg(values.size()), 180, !manual);
}

void TreeController::demoRotation(const QString& kind) {
    createTree(QStringLiteral("AVL"));
    const int id = m_treeStates.constLast().id;
    const QVector<QString> values =
        kind == QStringLiteral("LL")   ? QVector<QString>{"30", "20", "10"}
        : kind == QStringLiteral("RR") ? QVector<QString>{"10", "20", "30"}
        : kind == QStringLiteral("LR") ? QVector<QString>{"30", "10", "20"}
                                       : QVector<QString>{"10", "30", "20"};
    for (const QString& value : values) {
        add(id, value);
    }
}

void TreeController::convert(int id, const QString& type, int degree) {
    const TreeState* source = treeForId(id);
    if (!source || !isValidTreeType(type)) {
        setMessage(QStringLiteral("Дерево или тип не выбраны"));
        return;
    }
    settleCurrentAnimation();
    TreeState converted;
    converted.id = m_nextTreeId++;
    converted.type = type;
    converted.degree = std::clamp(degree, 2, 8);
    converted.position = source->position;
    const QVector<QString> values = keysOf(*source);
    if (type == QStringLiteral("Splay")) {
        const std::function<void(int, int)> insertMedian = [&](int first, int last) {
            if (first >= last) {
                return;
            }
            const int middle = first + (last - first) / 2;
            insertNode(converted, values.at(middle));
            insertMedian(first, middle);
            insertMedian(middle + 1, last);
        };
        insertMedian(0, values.size());
    } else {
        for (const QString& key : values) {
            insertBalanced(converted, key);
        }
    }

    qreal sourceMaxX = source->position.x() + 150.0;
    const QVariantList sourceLayout =
        snapshot(QVector<TreeState>{*source}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : sourceLayout) {
        sourceMaxX = std::max(sourceMaxX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    qreal convertedMinX = converted.position.x() + 150.0;
    const QVariantList convertedLayout =
        snapshot(QVector<TreeState>{converted}).value(QStringLiteral("nodes")).toList();
    for (const QVariant& value : convertedLayout) {
        convertedMinX =
            std::min(convertedMinX, value.toMap().value(QStringLiteral("x")).toDouble());
    }
    const qreal conversionGap = std::max<qreal>(900.0, sourceMaxX + 320.0 - convertedMinX);
    converted.position = source->position + QPointF(conversionGap, 0);

    m_operationPrimaryTreeId = id;
    m_operationSecondaryTreeId = converted.id;
    emit operationTreesChanged();

    QVector<TreeState> framesTrees = m_treeStates;
    framesTrees.push_back(converted);
    QVector<QVariantMap> frames;
    frames.push_back(stableSnapshot(m_treeStates, QStringLiteral("convert")));
    SnapshotOptions appearing;
    appearing.operation = QStringLiteral("convert");
    for (const NodeState& node : converted.nodes) {
        appearing.appearing.insert(node.id);
    }
    frames.push_back(snapshot(framesTrees, appearing));
    SnapshotOptions complete;
    complete.operation = QStringLiteral("convert");
    frames.push_back(snapshot(framesTrees, complete));
    m_treeStates.push_back(converted);
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(frames, QStringLiteral("Преобразование в %1").arg(type), 1000);
}

void TreeController::next() {
    if (m_playing) {
        pause();
    }
    if (m_step >= m_frames.size() - 1) {
        return;
    }
    ++m_step;
    rebuild();
    if (m_step >= m_frames.size() - 1) {
        pause();
    }
}

void TreeController::previous() {
    if (m_playing) {
        pause();
    }
    if (m_step <= 0) {
        return;
    }
    --m_step;
    rebuild();
}

void TreeController::play() {
    if (m_frames.size() < 2 || m_step >= m_frames.size() - 1) {
        return;
    }
    if (m_playing) {
        return;
    }
    m_playing = true;
    m_timer.start(std::max(1, qRound(m_frameDelay / m_speed)));
    emit playingChanged();
}

void TreeController::pause() {
    m_timer.stop();
    if (!m_playing) {
        return;
    }
    m_playing = false;
    emit playingChanged();
}

void TreeController::finish() {
    if (m_frames.isEmpty()) {
        return;
    }
    m_step = m_frames.size() - 1;
    pause();
    rebuild();
}

void TreeController::tick() {
    if (m_step >= m_frames.size() - 1) {
        pause();
        return;
    }
    ++m_step;
    rebuild();
    if (m_step >= m_frames.size() - 1) {
        pause();
    }
}
