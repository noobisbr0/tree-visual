#include "treecontroller.h"

#include <QSet>
#include <algorithm>
#include <functional>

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
