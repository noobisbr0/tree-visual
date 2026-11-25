#include <QtMath>
#include <algorithm>

#include "treecontroller.h"

// Split full pages before descending, so a promoted median always has room.
int TreeController::insertPageKey(TreeState& tree, const QString& key, const PageStep& step) {
    const int degree = tree.degree;
    const int capacity = 2 * degree - 1;
    if (tree.root < 0) {
        tree.root = m_nextNodeId++;
        tree.pages.insert(tree.root, {});
    }
    auto splitChild = [&](int parent, int index) {
        const int leftId = tree.pages.value(parent).children.at(index);
        Page left = tree.pages.value(leftId);
        const int rightId = m_nextNodeId++;
        const QString median = left.keys.at(degree - 1);
        Page right{left.keys.mid(degree), left.children.mid(degree)};
        left.keys.resize(degree - 1);
        if (!left.children.isEmpty()) {
            left.children.resize(degree);
        }
        tree.pages[leftId] = left;
        tree.pages.insert(rightId, right);
        tree.pages[parent].keys.insert(index, median);
        tree.pages[parent].children.insert(index + 1, rightId);
        if (step) {
            step(parent, QStringLiteral("Разделяем страницу и поднимаем медиану %1").arg(median));
        }
    };
    int current = tree.root;
    if (tree.pages.value(current).keys.size() == capacity) {
        tree.root = m_nextNodeId++;
        tree.pages.insert(tree.root, {{}, {current}});
        splitChild(tree.root, 0);
        current = tree.root;
    }
    while (true) {
        const Page page = tree.pages.value(current);
        const int index = std::lower_bound(page.keys.begin(), page.keys.end(), key,
                                           [](const QString& a, const QString& b) {
                                               return compareKeys(a, b) < 0;
                                           }) -
                          page.keys.begin();
        if (step) {
            step(current, QStringLiteral("Ищем позицию для %1").arg(key));
        }
        if (page.children.isEmpty()) {
            tree.pages[current].keys.insert(index, key);
            if (step) {
                step(current, QStringLiteral("Вставляем %1 в лист").arg(key));
            }
            return current;
        }
        int child = index;
        if (tree.pages.value(page.children[index]).keys.size() == capacity) {
            splitChild(current, index);
            if (compareKeys(key, tree.pages.value(current).keys[index]) > 0) {
                ++child;
            }
        }
        current = tree.pages.value(current).children[child];
    }
}

void TreeController::removePageKey(TreeState& tree, int id, const QString& key,
                                   const PageStep& step) {
    const Page page = tree.pages.value(id);
    int index = 0;
    while (index < page.keys.size() && compareKeys(page.keys[index], key) < 0) {
        ++index;
    }
    const bool found = index < page.keys.size() && page.keys[index] == key;
    step(id, QStringLiteral("Ищем ключ %1 на странице").arg(key));
    if (page.children.isEmpty()) {
        tree.pages[id].keys.removeAt(index);
        if (id == tree.root && tree.pages.value(id).keys.isEmpty()) {
            tree.pages.remove(id);
            tree.root = -1;
        }
        step(id, QStringLiteral("Удаляем %1 из листа").arg(key));
        return;
    }
    int child = page.children[index];
    if (found) {
        const int right = page.children[index + 1];
        const bool predecessor = tree.pages.value(child).keys.size() >= tree.degree;
        if (predecessor || tree.pages.value(right).keys.size() >= tree.degree) {
            child = predecessor ? child : right;
            Page leaf = tree.pages.value(child);
            while (!leaf.children.isEmpty()) {
                leaf = tree.pages.value(predecessor ? leaf.children.last() : leaf.children.first());
            }
            const QString substitute = predecessor ? leaf.keys.last() : leaf.keys.first();
            tree.pages[id].keys[index] = substitute;
            step(id, QStringLiteral("Заменяем %1 соседним ключом %2").arg(key, substitute));
            removePageKey(tree, child, substitute, step);
            return;
        }
    }
    if (found || tree.pages.value(child).keys.size() < tree.degree) {
        const int prev = index > 0 ? page.children[index - 1] : -1;
        const int next = index + 1 < page.children.size() ? page.children[index + 1] : -1;
        if (!found && prev >= 0 && tree.pages.value(prev).keys.size() >= tree.degree) {
            tree.pages[child].keys.prepend(page.keys[index - 1]);
            tree.pages[id].keys[index - 1] = tree.pages[prev].keys.takeLast();
            if (!tree.pages.value(prev).children.isEmpty()) {
                tree.pages[child].children.prepend(tree.pages[prev].children.takeLast());
            }
            step(child, QStringLiteral("Заимствуем ключ слева через родителя"));
        } else if (!found && next >= 0 && tree.pages.value(next).keys.size() >= tree.degree) {
            tree.pages[child].keys.append(page.keys[index]);
            tree.pages[id].keys[index] = tree.pages[next].keys.takeFirst();
            if (!tree.pages.value(next).children.isEmpty()) {
                tree.pages[child].children.append(tree.pages[next].children.takeFirst());
            }
            step(child, QStringLiteral("Заимствуем ключ справа через родителя"));
        } else {
            if (next < 0) {
                --index;
            }
            child = page.children[index];
            const Page sibling = tree.pages.take(page.children[index + 1]);
            tree.pages[child].keys.append(tree.pages[id].keys.takeAt(index));
            tree.pages[child].keys.append(sibling.keys);
            tree.pages[child].children.append(sibling.children);
            tree.pages[id].children.removeAt(index + 1);
            if (id == tree.root && tree.pages.value(id).keys.isEmpty()) {
                tree.root = child;
                tree.pages.remove(id);
            }
            step(child, QStringLiteral("Объединяем страницы с разделяющим ключом"));
        }
    }
    removePageKey(tree, child, key, step);
}

void TreeController::appendPageLayout(const TreeState& tree, const SnapshotOptions& options,
                                      QVariantList& nodes, QVariantList& edges) {
    const qreal minimumVerticalGap = 112.0;
    const qreal nodeHeight = 36.0;
    const qreal tangentLimit = std::tan(qDegreesToRadians(69.0));
    const qreal pageGap = 24.0;
    QHash<int, qreal> spans;
    std::function<qreal(int)> measure = [&](int id) {
        const Page page = tree.pages.value(id);
        qreal childrenWidth = 0;
        for (int child : page.children) {
            childrenWidth += measure(child);
        }
        if (page.children.size() > 1) {
            childrenWidth += (page.children.size() - 1) * pageGap;
        }
        qreal width = 24;
        for (const QString& key : page.keys) {
            width += std::max<qreal>(38, 12 + key.size() * 10);
        }
        return spans[id] = std::max(width, childrenWidth);
    };
    if (tree.root < 0) {
        return;
    }
    measure(tree.root);
    QHash<int, qreal> xPositions;
    QHash<int, int> parents;
    QHash<int, int> depths;
    std::function<void(int, int, int, qreal)> place = [&](int id, int parent, int depth, qreal x) {
        const Page page = tree.pages.value(id);
        xPositions.insert(id, x);
        parents.insert(id, parent);
        depths.insert(id, depth);
        qreal left = x;
        for (int child : page.children) {
            left -= spans.value(child) / 2;
        }
        if (page.children.size() > 1) {
            left -= (page.children.size() - 1) * pageGap / 2.0;
        }
        for (int child : page.children) {
            place(child, id, depth + 1, left + spans.value(child) / 2);
            left += spans.value(child) + pageGap;
        }
    };
    place(tree.root, -1, 0, tree.position.x() + 150);

    QHash<int, qreal> maximumHorizontalByDepth;
    int maximumDepth = 0;
    for (auto iterator = tree.pages.cbegin(); iterator != tree.pages.cend(); ++iterator) {
        const int id = iterator.key();
        const Page page = iterator.value();
        maximumDepth = std::max(maximumDepth, depths.value(id));
        for (const int child : page.children) {
            const qreal horizontalDistance =
                std::abs(xPositions.value(child) - xPositions.value(id));
            maximumHorizontalByDepth[depths.value(id)] =
                std::max(maximumHorizontalByDepth.value(depths.value(id)), horizontalDistance);
        }
    }
    QVector<qreal> depthY(maximumDepth + 1, tree.position.y() + 54);
    for (int depth = 1; depth <= maximumDepth; ++depth) {
        const qreal horizontalDistance = maximumHorizontalByDepth.value(depth - 1);
        const qreal verticalGap =
            std::max(minimumVerticalGap, nodeHeight + horizontalDistance / tangentLimit);
        depthY[depth] = depthY[depth - 1] + verticalGap;
    }

    std::function<void(int)> append = [&](int id) {
        const Page page = tree.pages.value(id);
        const int depth = depths.value(id);
        const qreal x = xPositions.value(id);
        const qreal y = depthY.value(depth, tree.position.y() + 54);
        nodes.append(
            QVariantMap{{"nodeId", id},
                        {"treeId", tree.id},
                        {"nodeType", tree.type},
                        {"key", page.keys.join(" | ")},
                        {"keys", page.keys},
                        {"parentId", parents.value(id)},
                        {"parent", parents.value(id)},
                        {"depth", depth},
                        {"x", x},
                        {"y", y},
                        {"color", "#2f8068"},
                        {"opacity", 1.0},
                        {"scale", 1.0},
                        {"priority", 0},
                        {"status", options.searching.contains(id) ? "searching" : "stable"}});
        if (parents.value(id) >= 0) {
            const int parent = parents.value(id);
            const qreal parentY = depthY.value(depth - 1, tree.position.y() + 54);
            edges.append(QVariantMap{{"edgeId", QString("%1:%2").arg(parent).arg(id)},
                                     {"treeId", tree.id},
                                     {"parentId", parent},
                                     {"childId", id},
                                     {"x1", xPositions.value(parent)},
                                     {"y1", parentY + nodeHeight / 2.0},
                                     {"x2", x},
                                     {"y2", y + nodeHeight / 2.0},
                                     {"opacity", 1.0},
                                     {"status", "stable"}});
        }
        for (const int child : page.children) {
            append(child);
        }
    };
    append(tree.root);
}

void TreeController::editPageKey(int id, const QString& key, bool insert) {
    settleCurrentAnimation();
    auto working = m_treeStates;
    TreeState& tree = working[treeIndex(id)];
    QVector<QVariantMap> frames{stableSnapshot(working, insert ? "insert" : "remove")};
    const PageStep record = [&](int page, const QString& label) {
        SnapshotOptions options;
        options.operation = insert ? "insert" : "remove";
        options.searching.insert(page);
        auto frame = snapshot(working, options);
        frame.insert("label", label);
        frames.append(frame);
    };
    if (insert) {
        insertPageKey(tree, key, record);
    } else {
        removePageKey(tree, tree.root, key, record);
    }
    appendFinalFrame(frames, working, insert ? "insert" : "remove");
    m_treeStates = working;
    refreshTreesVariant();
    emit treesChanged();
    beginAnimation(
        frames,
        (insert ? QStringLiteral("Добавление %1") : QStringLiteral("Удаление %1")).arg(key));
}
