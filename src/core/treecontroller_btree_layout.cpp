#include "treecontroller.h"

#include <QtMath>
#include <algorithm>
#include <functional>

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

