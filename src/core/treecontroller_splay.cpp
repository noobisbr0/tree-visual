#include "treecontroller.h"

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
