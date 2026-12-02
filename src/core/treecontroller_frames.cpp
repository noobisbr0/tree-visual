#include "treecontroller.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <limits>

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

