#include "treecontroller.h"

int TreeController::insertAvlBalanced(TreeState& tree, const QString& key) {
    const int id = insertNode(tree, key);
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
    return id;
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
