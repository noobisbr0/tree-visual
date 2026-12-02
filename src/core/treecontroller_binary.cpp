#include "treecontroller.h"

#include <QRandomGenerator>
#include <QSet>
#include <algorithm>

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
    if (tree.type == QStringLiteral("Treap")) {
        restoreTreapHeap(tree, node.id);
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
