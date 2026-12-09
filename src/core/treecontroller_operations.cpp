#include "treecontroller.h"

#include <QRandomGenerator>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <limits>

namespace {
// Return the absolute difference between two normalized, arbitrary-length integers.
QString keyDistance(const QString& a, const QString& b) {
    const bool negativeA = a.startsWith('-');
    const bool negativeB = b.startsWith('-');
    QString left = negativeA ? a.mid(1) : a;
    QString right = negativeB ? b.mid(1) : b;
    if (left.size() < right.size() || (left.size() == right.size() && left < right)) {
        std::swap(left, right);
    }
    right = right.rightJustified(left.size(), QLatin1Char('0'));
    QString result;
    int carry = 0;
    const bool add = negativeA != negativeB;
    for (int i = left.size() - 1; i >= 0; --i) {
        int digit = left[i].digitValue() + (add ? right[i].digitValue() : -right[i].digitValue()) + carry;
        if (add) {
            carry = digit / 10;
            digit %= 10;
        } else {
            carry = digit < 0 ? -1 : 0;
            if (digit < 0) digit += 10;
        }
        result.prepend(QChar(QLatin1Char('0').unicode() + digit));
    }
    if (carry > 0) result.prepend(QLatin1Char('1'));
    while (result.size() > 1 && result.startsWith(QLatin1Char('0'))) result.remove(0, 1);
    return result;
}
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
    if (key.isEmpty()) {
        setMessage(QStringLiteral("Введите целое число"));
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
        if (target->type != QStringLiteral("Splay") || target->root < 0) {
            setMessage(QStringLiteral("Ключ не найден"));
            return;
        }
        int closestId = -1;
        QString closestDistance;
        int current = target->root;
        while (current >= 0 && target->nodes.contains(current)) {
            const NodeState& node = target->nodes.value(current);
            const QString distance = keyDistance(node.key, key);
            if (closestId < 0 || compareKeys(distance, closestDistance) < 0 ||
                (compareKeys(distance, closestDistance) == 0 &&
                 compareKeys(node.key, target->nodes.value(closestId).key) < 0)) {
                closestId = current;
                closestDistance = distance;
            }
            current = compareKeys(key, node.key) < 0 ? node.left : node.right;
        }
        settleCurrentAnimation();
        QVector<TreeState> working = m_treeStates;
        QVector<QVariantMap> frames{stableSnapshot(working, QStringLiteral("splay"))};
        appendSearchFrames(frames, working, id, key, QStringLiteral("splay"));
        appendSplayFrames(frames, working, id, closestId, QStringLiteral("splay"));
        appendFinalFrame(frames, working, QStringLiteral("splay"));
        m_treeStates = working;
        refreshTreesVariant();
        emit treesChanged();
        beginAnimation(frames, QStringLiteral("Ключ не найден · Splay ближайшей вершины"), 1000);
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

