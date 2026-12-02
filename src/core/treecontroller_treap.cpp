#include "treecontroller.h"

#include <QSet>
#include <algorithm>
#include <functional>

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

void TreeController::restoreTreapHeap(TreeState& tree, int nodeId) {
    if (!tree.nodes.contains(nodeId)) {
        return;
    }
    const NodeState node = tree.nodes.value(nodeId);
    int parent = node.parent;
    while (parent >= 0 && higherPriority(node, tree.nodes.value(parent))) {
        if (tree.nodes.value(parent).left == nodeId) {
            rotateRight(tree, parent);
        } else {
            rotateLeft(tree, parent);
        }
        parent = tree.nodes.value(nodeId).parent;
    }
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

