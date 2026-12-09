import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import TreeVisual 1.0

ApplicationWindow {
    id: app
    visible: true
    width: 1400
    height: 860
    minimumWidth: 900
    minimumHeight: 600
    title: "Визуализатор деревьев"
    property bool darkTheme: false
    onDarkThemeChanged: { if (minimapCanvas) minimapCanvas.requestPaint() }
    property color ink: darkTheme ? "#f3f5f8" : "#28344a"
    property color muted: darkTheme ? "#a7b0bf" : "#8290a6"
    property color paper: darkTheme ? "#171a20" : "#f7f8fc"
    property color card: darkTheme ? "#242932" : "#ffffff"
    property color line: darkTheme ? "#39414e" : "#e7ebf2"
    property color blue: darkTheme ? "#8faef0" : "#7e9cd4"
    palette {
        window: paper
        windowText: ink
        base: darkTheme ? "#1c212a" : "#ffffff"
        alternateBase: darkTheme ? "#252b35" : "#f7f8fc"
        text: ink
        button: darkTheme ? "#2b313c" : "#ffffff"
        buttonText: ink
        brightText: darkTheme ? "#ffffff" : "#28344a"
        placeholderText: muted
        highlight: darkTheme ? "#536f9f" : "#8faef0"
        highlightedText: "#ffffff"
    }
    property int activeTreeId: 0
    property int detailTreeId: 0
    property string activeKey: ""
    property real activeNodeX: 0
    property real activeNodeY: 0
    property string pendingAction: ""
    property real canvasPadding: 900
    property real zoomFactor: 1
    property real lastPointerX: -1
    property real lastPointerY: -1
    property real sceneShiftX: 900
    property real sceneShiftY: 900
    property bool pendingZoomCamera: false
    property real pendingZoomContentX: 0
    property real pendingZoomContentY: 0
    property bool cameraChanging: false
    property bool fitInProgress: false
    property bool pinchSuspended: false
    property bool pinchWaitingForRelease: false
    property int visualGeneration: 0
    property bool treapAutoFitActive: false
    property bool treapAutoFitFirstDone: false
    property bool treapAutoFitSplitDone: false
    property bool treapAutoFitFinalDone: false
    property int treapAutoFitPrimary: 0
    property int treapAutoFitSecondary: 0
    property bool removeAnimationCameraLocked: false
    property bool animationCameraHold: false
    property bool animationFinalFitDone: false
    property int autoFitGeneration: 0
    onDetailTreeIdChanged: {
        pendingZoomCamera = false
        zoomCameraTimer.stop()
        fitInProgress = false
        fitGeometryTimer.stop()
        fitCenterTimer.stop()
        pinchSuspended = false
        pinchWaitingForRelease = false
        treapAutoFitActive = false
        removeAnimationCameraLocked = false
        animationCameraHold = false
        if (detailTreeId === 0) {
            fitTimer.stop()
            canvas.cancelFlick()
            fitCatalog()
        } else {
            fitTimer.restart()
        }
        visualNodes.clear()
        visualEdges.clear()
        visualGeneration += 1
        pendingNodeReveals = ({})
        nodeRevealScheduled = false
        nodeSourceIds = ({})
        edgeSourceIds = ({})
        Qt.callLater(function() {
            syncVisualNodes()
            syncVisualEdges()
        })
    }
    TreeController { id: ctl }
    Connections {
        target: ctl
        function onFrameChanged() {
            if (ctl.stepCount < 2)
                return
            if (ctl.step < ctl.stepCount - 1) {
                animationFinalFitDone = false
            } else if (!animationFinalFitDone) {
                animationFinalFitDone = true
                var fitGeneration = autoFitGeneration
                Qt.callLater(function() {
                    if (fitGeneration === autoFitGeneration && ctl.step === ctl.stepCount - 1)
                        fitCanvas()
                })
            }
            if (detailTreeId <= 0)
                return
            if (ctl.operation !== "" && ctl.operation !== "complete")
                animationCameraHold = true
            if (animationCameraHold && ctl.operation === "complete"
                    && ctl.step === ctl.stepCount - 1)
                Qt.callLater(function() { animationCameraHold = false })
            var startsTreapAnimation = (ctl.operation === "split" || ctl.operation === "merge"
                    || ctl.operation === "splay-delete")
                    && ctl.operationPrimaryTreeId > 0 && ctl.operationSecondaryTreeId > 0
            if (startsTreapAnimation && (!treapAutoFitActive
                    || treapAutoFitPrimary !== ctl.operationPrimaryTreeId
                    || treapAutoFitSecondary !== ctl.operationSecondaryTreeId)) {
                treapAutoFitActive = true
                treapAutoFitFirstDone = false
                treapAutoFitSplitDone = false
                treapAutoFitFinalDone = false
                treapAutoFitPrimary = ctl.operationPrimaryTreeId
                treapAutoFitSecondary = ctl.operationSecondaryTreeId
            }
            if (ctl.operation === "remove")
                removeAnimationCameraLocked = true
            if (treapAutoFitActive)
                Qt.callLater(function() {
                    if (detailTreeId > 0 && treapAutoFitActive) {
                        var hasSeparatedTree = false
                        for (var i = 0; i < ctl.nodes.length; ++i) {
                            if (ctl.nodes[i].treeId === treapAutoFitSecondary) {
                                hasSeparatedTree = true
                                break
                            }
                        }
                        var isFinalFrame = ctl.step === ctl.stepCount - 1
                        if (!treapAutoFitFirstDone) {
                            treapAutoFitFirstDone = true
                            fitCanvas()
                        } else if (!treapAutoFitSplitDone
                                   && (ctl.operation === "split" || ctl.operation === "splay-delete")
                                   && hasSeparatedTree) {
                            treapAutoFitSplitDone = true
                            fitCanvas()
                        } else if (!treapAutoFitFinalDone && isFinalFrame) {
                            treapAutoFitFinalDone = true
                            fitCanvas()
                            visualGeneration += 1
                            pendingNodeReveals = ({})
                            nodeRevealScheduled = false
                            visualNodes.clear()
                            visualEdges.clear()
                            nodeSourceIds = ({})
                            edgeSourceIds = ({})
                            syncVisualNodes()
                            syncVisualEdges()
                            treapAutoFitActive = false
                        } else {
                            fitInProgress = true
                            fitGeometryTimer.restart()
                        }
                    }
                })
            else if (removeAnimationCameraLocked)
                Qt.callLater(function() {
                    if (removeAnimationCameraLocked && ctl.step === ctl.stepCount - 1)
                        removeAnimationCameraLocked = false
                })
        }
    }
    ListModel { id: visualTrees }
    ListModel { id: visualNodes }
    ListModel { id: visualEdges }
    property var treeSourceIds: ({})
    property var nodeSourceIds: ({})
    property var edgeSourceIds: ({})
    property var pendingNodeReveals: ({})
    property bool nodeRevealScheduled: false

    function syncVisualTrees() {
        var source = ctl.trees
        var present = {}
        var visualIndex = {}
        for (var existing = 0; existing < visualTrees.count; ++existing) {
            visualIndex["" + visualTrees.get(existing).treeId] = existing
        }
        for (var s = 0; s < source.length; ++s) {
            present["" + source[s].id] = true
        }
        treeSourceIds = present
        for (var i = 0; i < source.length; ++i) {
            var item = source[i]
            var mapped = { treeId: item.id, treeType: item.type, treeDegree: item.degree, treeKeyCount: item.keys.length, treeOpacity: 1 }
            var found = visualIndex["" + item.id]
            if (found === undefined) {
                mapped.treeOpacity = 0
                visualTrees.append(mapped)
                revealTree(item.id)
            } else {
                for (var role in mapped) {
                    visualTrees.setProperty(found, role, mapped[role])
                }
            }
        }
        var hasRetiring = false
        for (var r = 0; r < visualTrees.count; ++r) {
            if (!present["" + visualTrees.get(r).treeId]) {
                visualTrees.setProperty(r, "treeOpacity", 0)
                hasRetiring = true
            }
        }
        if (hasRetiring) {
            treeExitTimer.restart()
        }
    }

    function revealTree(treeId) {
        Qt.callLater(function() {
            for (var i = 0; i < visualTrees.count; ++i)
                if ("" + visualTrees.get(i).treeId === "" + treeId && treeSourceIds["" + treeId]) {
                    visualTrees.setProperty(i, "treeOpacity", 1)
                }
        })
    }

    function syncVisualNodes() {
        var source = ctl.nodes
        var present = {}
        var visualIndex = {}
        for (var existing = 0; existing < visualNodes.count; ++existing)
            visualIndex["" + visualNodes.get(existing).nodeId] = existing
        for (var s = 0; s < source.length; ++s)
            if (treeIsRendered(source[s].treeId)) present["" + source[s].nodeId] = true
        nodeSourceIds = present
        for (var i = 0; i < source.length; ++i) {
            var item = source[i]
            if (!treeIsRendered(item.treeId)) continue
            var mapped = { nodeId: item.nodeId, treeId: item.treeId, nodeX: item.x, nodeY: item.y, key: item.key, nodeColor: item.color, nodeType: item.nodeType, priority: item.priority, parentId: item.parentId, depth: item.depth, nodeStatus: item.status, nodeOpacity: item.opacity, nodeScale: item.scale }
            var found = visualIndex["" + item.nodeId]
            if (found === undefined) {
                var initial = {}
                for (var role in mapped) initial[role] = mapped[role]
                initial.nodeOpacity = fitInProgress ? item.opacity : 0
                initial.nodeScale = fitInProgress ? item.scale : Math.min(0.72, item.scale)
                visualNodes.append(initial)
                revealNode(item.nodeId, item.opacity, item.scale)
            } else {
                for (var updateRole in mapped) visualNodes.setProperty(found, updateRole, mapped[updateRole])
            }
        }
        var hasRetiring = false
        for (var r = 0; r < visualNodes.count; ++r) {
            if (!present["" + visualNodes.get(r).nodeId]) {
                visualNodes.setProperty(r, "nodeStatus", "removing")
                visualNodes.setProperty(r, "nodeOpacity", 0)
                visualNodes.setProperty(r, "nodeScale", 0.72)
                hasRetiring = true
            }
        }
        if (hasRetiring) nodeExitTimer.restart()
        if (!treapAnimationCameraLocked())
            updateSceneShift()
        if (minimapCanvas)
            minimapCanvas.requestPaint()
        if (edgeCanvas)
            edgeCanvas.requestPaint()
    }

    function revealNode(nodeId, targetOpacity, targetScale) {
        pendingNodeReveals["" + nodeId] = { opacity: targetOpacity, scale: targetScale }
        if (nodeRevealScheduled)
            return
        nodeRevealScheduled = true
        var generation = visualGeneration
        Qt.callLater(function() {
            if (generation !== visualGeneration)
                return
            var reveals = pendingNodeReveals
            pendingNodeReveals = ({})
            nodeRevealScheduled = false
            for (var i = 0; i < visualNodes.count; ++i) {
                var id = "" + visualNodes.get(i).nodeId
                var target = reveals[id]
                if (target !== undefined && nodeSourceIds[id]) {
                    visualNodes.setProperty(i, "nodeOpacity", target.opacity)
                    visualNodes.setProperty(i, "nodeScale", target.scale)
                }
            }
        })
    }

    function syncVisualEdges() {
        var source = ctl.edges
        var present = {}
        var visualIndex = {}
        for (var existing = 0; existing < visualEdges.count; ++existing)
            visualIndex["" + visualEdges.get(existing).edgeId] = existing
        for (var s = 0; s < source.length; ++s)
            if (treeIsRendered(source[s].treeId)) present["" + source[s].edgeId] = true
        edgeSourceIds = present
        for (var i = 0; i < source.length; ++i) {
            var item = source[i]
            if (!treeIsRendered(item.treeId)) continue
            var mapped = { edgeId: item.edgeId, treeId: item.treeId, parentId: item.parentId, childId: item.childId, edgeX1: item.x1, edgeY1: item.y1, edgeX2: item.x2, edgeY2: item.y2, edgeStatus: item.status, edgeOpacity: item.opacity }
            var found = visualIndex["" + item.edgeId]
            if (found === undefined) {
                var initial = {}
                for (var role in mapped) initial[role] = mapped[role]
                initial.edgeOpacity = item.opacity
                visualEdges.append(initial)
            } else {
                for (var updateRole in mapped) visualEdges.setProperty(found, updateRole, mapped[updateRole])
            }
        }
        for (var r = 0; r < visualEdges.count; ++r) {
            if (!present["" + visualEdges.get(r).edgeId]) {
                visualEdges.remove(r)
                --r
            }
        }
        if (edgeCanvas)
            edgeCanvas.requestPaint()
    }

    function revealEdge(edgeId, targetOpacity) {
        Qt.callLater(function() {
            for (var i = 0; i < visualEdges.count; ++i) {
                if ("" + visualEdges.get(i).edgeId === "" + edgeId) {
                    if (edgeSourceIds["" + edgeId]) visualEdges.setProperty(i, "edgeOpacity", targetOpacity)
                    return
                }
            }
        })
    }
    Timer { id: nodeExitTimer; interval: 360; repeat: false; onTriggered: {
        for (var i = visualNodes.count - 1; i >= 0; --i)
            if (!nodeSourceIds["" + visualNodes.get(i).nodeId]) visualNodes.remove(i)
    } }
    Timer { id: edgeExitTimer; interval: 300; repeat: false; onTriggered: {
        for (var i = visualEdges.count - 1; i >= 0; --i)
            if (!edgeSourceIds["" + visualEdges.get(i).edgeId]) visualEdges.remove(i)
    } }
    Timer { id: treeExitTimer; interval: 360; repeat: false; onTriggered: {
        for (var i = visualTrees.count - 1; i >= 0; --i)
            if (!treeSourceIds["" + visualTrees.get(i).treeId]) visualTrees.remove(i)
    } }
    Timer { id: fitTimer; interval: 16; repeat: false; onTriggered: fitCanvas() }
    Timer { id: fitCenterTimer; interval: 32; repeat: true; onTriggered: {
        if (fitInProgress && !treapAnimationCameraLocked())
            centerFitCamera()
        else
            stop()
    } }
    Timer { id: fitGeometryTimer; interval: Math.max(120, ctl.frameDuration + 40); repeat: false; onTriggered: { fitInProgress = false; releasePinchIfIdle() } }
    Timer { id: zoomCameraTimer; interval: 0; repeat: false; onTriggered: applyPendingZoomCamera() }
    Timer { id: cameraStableTimer; interval: 80; repeat: false; onTriggered: cameraChanging = false }
    Connections { target: ctl; function onFrameChanged() { syncVisualNodes(); syncVisualEdges() } function onTreesChanged() { syncVisualTrees() } }
    Component.onCompleted: { syncVisualTrees(); syncVisualNodes(); syncVisualEdges() }

    function ask(action) { pendingAction = action; keyDialog.open() }
    function applyAction() {
        var k = keyField.text.trim()
        if (pendingAction === "add") ctl.add(activeTreeId, k)
        else if (pendingAction === "remove") ctl.remove(activeTreeId, k)
        else if (pendingAction === "splay") ctl.splay(activeTreeId, k)
        else if (pendingAction === "split") ctl.split(activeTreeId, k)
        keyField.clear(); keyDialog.close()
    }
    function typeFor(id) { for (var i = 0; i < ctl.trees.length; ++i) if (ctl.trees[i].id === id) return ctl.trees[i].type; return "" }
    function conversionTypes() {
        var current = typeFor(activeTreeId)
        var result = []
        var types = ["AVL", "RB", "Treap", "B-tree", "Splay"]
        for (var i = 0; i < types.length; ++i)
            if (types[i] !== current) result.push(types[i])
        return result
    }
    function openCardContext(treeId) {
        activeTreeId = treeId
        cardMenu.treeId = treeId
        cardMenu.open()
    }
    function pageNodeWidth(pageKeys) {
        var width = 24
        for (var i = 0; i < pageKeys.length; ++i)
            width += Math.max(38, 12 + ("" + pageKeys[i]).length * 10)
        return width
    }
    function treeIsRendered(treeId) {
        if (detailTreeId <= 0)
            return false
        if (ctl.operation === "merge" || ctl.operation === "split" || ctl.operation === "splay-delete" || conversionInProgress()
                || (ctl.operation === "complete" && ctl.splitPivot !== ""
                    && ctl.operationPrimaryTreeId > 0 && ctl.operationSecondaryTreeId > 0))
            return treeId === ctl.operationPrimaryTreeId || treeId === ctl.operationSecondaryTreeId
        if (treeId === detailTreeId)
            return true
        return (ctl.operation === "split" || ctl.operation === "merge"
            || (ctl.operation === "complete" && ctl.splitPivot !== ""
                && ctl.operationPrimaryTreeId > 0 && ctl.operationSecondaryTreeId > 0))
            && treeVisibleInOperation(treeId)
    }
    function treapTrees() {
        var result = []
        for (var i = 0; i < ctl.trees.length; ++i)
            if (ctl.trees[i].type === "Treap" && ctl.trees[i].id !== activeTreeId)
                result.push(ctl.trees[i])
        return result
    }
    function activeTreeType() { return typeFor(activeTreeId > 0 ? activeTreeId : detailTreeId) }
    function originX(id) { for (var i = 0; i < ctl.trees.length; ++i) if (ctl.trees[i].id === id) return ctl.trees[i].x + 150; return 0 }
    function viewOriginX() { return originX(detailTreeId > 0 ? detailTreeId : activeTreeId) }
    function conversionInProgress() {
        return ctl.operation === "convert" && (ctl.playing || ctl.step < ctl.stepCount - 1)
    }
    function showAllTrees() {
        return ctl.operation === "split" || ctl.operation === "merge" || conversionInProgress()
            || (ctl.operation === "complete" && ctl.splitPivot !== ""
                && ctl.operationPrimaryTreeId > 0 && ctl.operationSecondaryTreeId > 0)
    }
    function treapAnimationCameraLocked() {
        return removeAnimationCameraLocked || treapAutoFitActive
            || animationCameraHold
            || ctl.operation === "remove"
            || ctl.operation === "split" || ctl.operation === "merge"
            || ctl.operation === "splay-delete"
            || ctl.operation.indexOf("rb-delete") === 0
            || (ctl.stepCount > 1 && ctl.operation !== "" && ctl.operation !== "complete")
    }
    function treeVisibleInOperation(treeId) {
        if (!showAllTrees()) return false
        if (ctl.operation === "merge")
            return treeId === ctl.operationPrimaryTreeId || treeId === ctl.operationSecondaryTreeId
        if (conversionInProgress())
            return treeId === ctl.operationPrimaryTreeId || treeId === ctl.operationSecondaryTreeId
        if (ctl.operation === "split" || (ctl.operation === "complete" && ctl.splitPivot !== ""
                && ctl.operationPrimaryTreeId > 0 && ctl.operationSecondaryTreeId > 0))
            return treeId === ctl.operationPrimaryTreeId || treeId === ctl.operationSecondaryTreeId
        return true
    }
    function splitOtherTreeId() {
        if (ctl.operationSecondaryTreeId > 0)
            return ctl.operationSecondaryTreeId
        var candidate = 0
        for (var i = 0; i < ctl.trees.length; ++i) {
            var tree = ctl.trees[i]
            if (tree.id !== detailTreeId && tree.type === "Treap")
                candidate = Math.max(candidate, tree.id)
        }
        return candidate
    }
    function splitHasTwoTrees() {
        var ids = {}
        var count = 0
        for (var i = 0; i < ctl.nodes.length; ++i) {
            var node = ctl.nodes[i]
            if (!treeIsRendered(node.treeId) || ids["" + node.treeId]) continue
            ids["" + node.treeId] = true
            ++count
        }
        return count >= 2
    }
    function renderedNodeCount() {
        var count = 0
        for (var i = 0; i < ctl.nodes.length; ++i)
            if (treeIsRendered(ctl.nodes[i].treeId)) ++count
        return count
    }
    function splitNodeHalfWidth(node) {
        if (node.nodeType === "B-tree")
            return pageNodeWidth(("" + node.key).split(" | ")) / 2
        return Math.max(46, ("" + node.key).length * 8 + 24) / 2
    }
    function splitBoundaryX() {
        var other = splitOtherTreeId()
        if (other <= 0)
            return 700
        var leftMax = -1e9
        var rightMin = 1e9
        for (var i = 0; i < ctl.nodes.length; ++i) {
            var node = ctl.nodes[i]
            var halfWidth = splitNodeHalfWidth(node)
            if (node.treeId === detailTreeId)
                leftMax = Math.max(leftMax, node.x + halfWidth)
            else if (node.treeId === other)
                rightMin = Math.min(rightMin, node.x - halfWidth)
        }
        if (leftMax > -1e9 && rightMin < 1e9 && rightMin > leftMax)
            return 600 + (leftMax + rightMin) / 2 - viewOriginX()
        return 600 + (originX(detailTreeId) + originX(other)) / 2 - viewOriginX()
    }
    function treeScale() { return Math.min(4, Math.max(0.01, zoomFactor)) }
    function basePivotX() { return canvasPadding + 600 }
    function basePivotY() { return canvasPadding + 160 }
    function updateSceneShift() {
        var minimumX = 1e9
        var minimumY = 1e9
        var origin = viewOriginX()
        var scale = treeScale()
        var pivotX = basePivotX()
        var pivotY = basePivotY()
        var nodes = ctl.nodes
        for (var i = 0; i < nodes.length; ++i) {
            var node = nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var rawX = node.x - origin + 600 + canvasPadding
            var rawY = node.y + canvasPadding
            minimumX = Math.min(minimumX, pivotX + (rawX - pivotX) * scale)
            minimumY = Math.min(minimumY, pivotY + (rawY - pivotY) * scale)
        }
        sceneShiftX = minimumX === 1e9 ? canvasPadding : Math.max(canvasPadding, canvasPadding - minimumX)
        sceneShiftY = minimumY === 1e9 ? canvasPadding : Math.max(canvasPadding, canvasPadding - minimumY)
    }
    function zoomAt(factor, anchorX, anchorY) {
        if (detailTreeId === 0)
            return
        autoFitGeneration += 1
        fitTimer.stop()
        fitInProgress = false
        fitGeometryTimer.stop()
        fitCenterTimer.stop()
        cameraChanging = true
        if (!pinchZoom || !pinchZoom.active)
            cameraStableTimer.restart()
        var oldScale = treeScale()
        var oldPivotX = sceneShiftX + basePivotX()
        var oldPivotY = sceneShiftY + basePivotY()
        var cameraX = pendingZoomCamera ? pendingZoomContentX : canvas.contentX
        var cameraY = pendingZoomCamera ? pendingZoomContentY : canvas.contentY
        var contentAnchorX = cameraX + anchorX
        var contentAnchorY = cameraY + anchorY
        zoomFactor = Math.min(4, Math.max(0.01, zoomFactor * factor))
        var newScale = treeScale()
        if (oldScale <= 0 || newScale === oldScale)
            return
        updateSceneShift()
        var ratio = newScale / oldScale
        var newPivotX = sceneShiftX + basePivotX()
        var newPivotY = sceneShiftY + basePivotY()
        pendingZoomContentX = newPivotX + (contentAnchorX - oldPivotX) * ratio - anchorX
        pendingZoomContentY = newPivotY + (contentAnchorY - oldPivotY) * ratio - anchorY
        pendingZoomCamera = true
        zoomCameraTimer.restart()
    }
    function suspendPinch() {
        pinchSuspended = true
        pinchWaitingForRelease = pinchZoom && pinchZoom.active
        Qt.callLater(releasePinchIfIdle)
    }
    function releasePinchIfIdle() {
        if (!fitInProgress && pinchZoom && !pinchZoom.active) {
            pinchWaitingForRelease = false
            pinchSuspended = false
        }
    }
    function applyPendingZoomCamera() {
        if (!pendingZoomCamera)
            return
        canvas.contentX = Math.max(0, Math.min(Math.max(0, canvas.contentWidth - canvas.width), pendingZoomContentX))
        canvas.contentY = Math.max(0, Math.min(Math.max(0, canvas.contentHeight - canvas.height), pendingZoomContentY))
        pendingZoomCamera = false
        if (edgeCanvas)
            edgeCanvas.requestPaint()
    }
    function zoomIn() {
        zoomAt(1.2, canvas.width / 2, canvas.height / 2)
    }
    function zoomOut() {
        zoomAt(1 / 1.2, canvas.width / 2, canvas.height / 2)
    }
    function resetZoom() {
        suspendPinch()
        fitInProgress = true
        fitGeometryTimer.restart()
        fitCenterTimer.stop()
        pendingZoomCamera = false
        zoomCameraTimer.stop()
        canvas.cancelFlick()
        cameraChanging = true
        cameraStableTimer.restart()
        zoomFactor = 1
        centerFitCamera()
        fitCenterTimer.restart()
    }
    function geometryAnimationDuration() { return fitInProgress || cameraChanging || ctl.nodes.length > 80 ? 0 : ctl.frameDuration }
    function displayX(raw) { return sceneShiftX + basePivotX() + (raw - basePivotX()) * treeScale() }
    function displayY(raw) { return sceneShiftY + basePivotY() + (raw - basePivotY()) * treeScale() }
    function requiredContentWidth() {
        var minimum = 0
        var maximum = Math.max(4200 * treeScale(), canvasPadding + 1200)
        var rawMinimum = 1e9
        var rawMaximum = -1e9
        var origin = viewOriginX()
        var nodes = ctl.nodes
        for (var i = 0; i < nodes.length; ++i) {
            var node = nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var raw = node.x - origin + 600 + canvasPadding
            rawMinimum = Math.min(rawMinimum, raw)
            rawMaximum = Math.max(rawMaximum, raw)
            var rendered = displayX(node.x - origin + 600 + canvasPadding)
            minimum = Math.min(minimum, rendered - canvasPadding)
            maximum = Math.max(maximum, rendered + canvasPadding)
        }
        var worldWidth = rawMinimum === 1e9 ? 0 : (rawMaximum - rawMinimum) * treeScale()
        if (fitInProgress && rawMinimum !== 1e9)
            return Math.max(canvas.width, worldWidth + canvasPadding * 2)
        return Math.max(canvas.width, maximum - minimum, maximum + canvasPadding,
            worldWidth + canvas.width + canvasPadding * 2)
    }
    function requiredContentHeight() {
        var minimum = 0
        var maximum = Math.max(5200 * treeScale(), canvasPadding + 900)
        var rawMinimum = 1e9
        var rawMaximum = -1e9
        var nodes = ctl.nodes
        for (var i = 0; i < nodes.length; ++i) {
            var node = nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var raw = node.y + canvasPadding
            rawMinimum = Math.min(rawMinimum, raw)
            rawMaximum = Math.max(rawMaximum, raw)
            var rendered = displayY(node.y + canvasPadding)
            minimum = Math.min(minimum, rendered - canvasPadding)
            maximum = Math.max(maximum, rendered + canvasPadding)
        }
        var worldHeight = rawMinimum === 1e9 ? 0 : (rawMaximum - rawMinimum) * treeScale()
        if (fitInProgress && rawMinimum !== 1e9)
            return Math.max(canvas.height, worldHeight + canvasPadding * 2)
        return Math.max(canvas.height, maximum - minimum, maximum + canvasPadding,
            worldHeight + canvas.height + canvasPadding * 2)
    }
    function minimapBounds() {
        var bounds = { minX: 1e9, maxX: -1e9, minY: 1e9, maxY: -1e9 }
        var origin = viewOriginX()
        var nodes = ctl.nodes
        for (var i = 0; i < nodes.length; ++i) {
            var node = nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var rawX = node.x - origin + 600 + canvasPadding
            var rawY = node.y + canvasPadding
            bounds.minX = Math.min(bounds.minX, rawX)
            bounds.maxX = Math.max(bounds.maxX, rawX)
            bounds.minY = Math.min(bounds.minY, rawY)
            bounds.maxY = Math.max(bounds.maxY, rawY)
        }
        if (bounds.minX === 1e9)
            return null
        var marginX = Math.max(80, (bounds.maxX - bounds.minX) * 0.04)
        var marginY = Math.max(80, (bounds.maxY - bounds.minY) * 0.04)
        bounds.minX -= marginX
        bounds.maxX += marginX
        bounds.minY -= marginY
        bounds.maxY += marginY
        return bounds
    }
    function focusMinimapPoint(rawX, rawY) {
        cameraChanging = true
        cameraStableTimer.restart()
        updateSceneShift()
        canvas.contentX = Math.max(0, Math.min(Math.max(0, canvas.contentWidth - canvas.width),
            displayX(rawX) - canvas.width / 2))
        canvas.contentY = Math.max(0, Math.min(Math.max(0, canvas.contentHeight - canvas.height),
            displayY(rawY) - canvas.height / 2))
    }
    function operationBadgeX() {
        var min = 1e9
        var max = -1e9
        var origin = viewOriginX()
        for (var i = 0; i < ctl.nodes.length; ++i) {
            var node = ctl.nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var x = displayX(node.x - origin + 600 + canvasPadding)
            min = Math.min(min, x)
            max = Math.max(max, x)
        }
        return min === 1e9 ? canvasPadding + canvas.width / 2 : (min + max) / 2
    }
    function operationBadgeY() {
        var min = 1e9
        for (var i = 0; i < ctl.nodes.length; ++i) {
            var node = ctl.nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            min = Math.min(min, displayY(node.y + canvasPadding))
        }
        var desired = min === 1e9 ? canvas.contentY + 20 : Math.max(18 + canvasPadding / 2, min - 60)
        var top = canvas.contentY + 18
        var bottom = Math.max(top, canvas.contentY + canvas.height - 52)
        return Math.max(top, Math.min(bottom, desired))
    }
    function fitCanvas() {
        if (detailTreeId === 0) {
            fitCatalog()
            return
        }
        fitInProgress = true
        suspendPinch()
        fitGeometryTimer.restart()
        pendingZoomCamera = false
        zoomCameraTimer.stop()
        canvas.cancelFlick()
        syncVisualNodes()
        syncVisualEdges()
        var rawMinX = 1e9
        var rawMaxX = -1e9
        var rawMinY = 1e9
        var rawMaxY = -1e9
        var origin = viewOriginX()
        var nodes = ctl.nodes
        for (var i = 0; i < nodes.length; ++i) {
            var node = nodes[i]
            if (!treeIsRendered(node.treeId)) continue
            var rawX = node.x - origin + 600 + canvasPadding
            var rawY = node.y + canvasPadding
            rawMinX = Math.min(rawMinX, rawX)
            rawMaxX = Math.max(rawMaxX, rawX)
            rawMinY = Math.min(rawMinY, rawY)
            rawMaxY = Math.max(rawMaxY, rawY)
        }
        if (rawMinX === 1e9) {
            canvas.contentX = Math.max(0, (canvas.contentWidth - canvas.width) / 2)
            canvas.contentY = Math.max(0, (canvas.contentHeight - canvas.height) / 2)
            return
        }

        var availableWidth = Math.max(160, canvas.width - 180)
        var availableHeight = Math.max(160, canvas.height - 180)
        var fitScale = Math.min(1,
            availableWidth / Math.max(160, rawMaxX - rawMinX + 100),
            availableHeight / Math.max(160, rawMaxY - rawMinY + 100))
        fitScale = Math.max(0.01, Math.min(4, fitScale))
        if (Math.abs(zoomFactor - fitScale) > 0.001) {
            cameraChanging = true
            cameraStableTimer.restart()
            zoomFactor = fitScale
            updateSceneShift()
            if (edgeCanvas)
                edgeCanvas.requestPaint()
            fitTimer.restart()
            fitCenterTimer.restart()
            return
        }

        centerFitCamera()
        fitCenterTimer.restart()
    }
    function centerFitCamera() {
        if (detailTreeId <= 0)
            return
        var origin = viewOriginX()
        var rawMinX = 1e9
        var rawMaxX = -1e9
        var rawMinY = 1e9
        var rawMaxY = -1e9
        for (var renderedIndex = 0; renderedIndex < ctl.nodes.length; ++renderedIndex) {
            var renderedNode = ctl.nodes[renderedIndex]
            if (detailTreeId > 0 && renderedNode.treeId !== detailTreeId && !showAllTrees()) continue
            var rawX = renderedNode.x - origin + 600 + canvasPadding
            var rawY = renderedNode.y + canvasPadding
            rawMinX = Math.min(rawMinX, rawX)
            rawMaxX = Math.max(rawMaxX, rawX)
            rawMinY = Math.min(rawMinY, rawY)
            rawMaxY = Math.max(rawMaxY, rawY)
        }
        if (rawMinX === 1e9)
            return
        var rawCenterX = (rawMinX + rawMaxX) / 2
        var rawCenterY = (rawMinY + rawMaxY) / 2
        sceneShiftX = canvas.contentWidth / 2 - basePivotX()
            - (rawCenterX - basePivotX()) * treeScale()
        sceneShiftY = canvas.contentHeight / 2 - basePivotY()
            - (rawCenterY - basePivotY()) * treeScale()
        canvas.contentX = Math.max(0, (canvas.contentWidth - canvas.width) / 2)
        canvas.contentY = Math.max(0, (canvas.contentHeight - canvas.height) / 2)
        canvas.returnToBounds()
    }
    function catalogCardX(index) { return catalogCanvas.catalogCardX(index) }
    function catalogCardY(index) { return catalogCanvas.catalogCardY(index) }
    function fitCatalog() { catalogCanvas.fit() }

    header: Rectangle { id: header; height: detailTreeId > 0 ? 148 : 82; color: card; border.color: line
        ColumnLayout { anchors.fill: parent; anchors.leftMargin: 28; anchors.rightMargin: 28; anchors.topMargin: 8; anchors.bottomMargin: 8; spacing: 8
            RowLayout { Layout.fillWidth: true; spacing: 16
                ColumnLayout { Layout.minimumWidth: 220; Layout.preferredWidth: 270; spacing: 1
                    Label { text: "Визуализатор деревьев"; color: ink; font.pixelSize: 23; font.weight: Font.DemiBold }
                    Label { text: "операции над деревьями"; color: muted; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                }
                RowLayout { visible: detailTreeId === 0; Layout.preferredWidth: newType.currentText === "B-tree" ? 370 : 300; Layout.minimumWidth: newType.currentText === "B-tree" ? 370 : 300; spacing: 8
                    ComboBox { id: newType; model: ["AVL", "RB", "Treap", "B-tree", "Splay"]; width: 118 }
                    SpinBox { id: degree; from: 2; to: 5; value: 2; visible: newType.currentText === "B-tree"; width: 68 }
                    Label { visible: newType.currentText === "B-tree"; text: "t - минимальная степень"; color: muted; font.pixelSize: 11 }
                    Button { onClicked: ctl.createTree(newType.currentText, degree.value); Layout.preferredWidth: 136; Layout.preferredHeight: 38
                        background: Rectangle { radius: 11; color: blue; border.color: darkTheme ? "#b9cbf5" : "#5f7fc5"; border.width: 1 }
                        contentItem: Row { spacing: 7; anchors.centerIn: parent
                            Text { text: "＋"; color: "white"; font.pixelSize: 19; font.weight: Font.DemiBold }
                            Text { text: "Новое дерево"; color: "white"; font.pixelSize: 12; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Label { visible: detailTreeId > 0; text: "Дерево #" + detailTreeId; color: ink; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.maximumWidth: 180 }
                Label { visible: detailTreeId > 0 && activeTreeType() === "RB"; text: "Красно-чёрное дерево"; color: darkTheme ? "#e9a46a" : "#a8622d"; font.weight: Font.DemiBold }
                Button { visible: detailTreeId > 0; text: "‹ Каталог"; onClicked: { detailTreeId = 0; ctl.pause() } }
                Button { visible: detailTreeId === 0; text: "Вписать"; onClicked: fitCatalog() }
                Button { text: darkTheme ? "☀" : "☾"; onClicked: darkTheme = !darkTheme; Layout.preferredWidth: 48 }
            }
            Flickable { visible: detailTreeId > 0; Layout.fillWidth: true; Layout.preferredHeight: 48; contentWidth: actionRow.implicitWidth + 20; contentHeight: height; clip: true; boundsBehavior: Flickable.StopAtBounds
                RowLayout { id: actionRow; height: parent.height; spacing: 8
                    Button { text: "Случайные ключи"; enabled: activeTreeId > 0 && !ctl.playing; onClicked: randomDialog.open() }
                    Button { text: "＋ Ключ"; enabled: !ctl.playing; onClicked: { pendingAction = "add"; keyDialog.open() } }
                    Button { text: "Удалить"; enabled: !ctl.playing; onClicked: { pendingAction = "remove"; keyDialog.open() } }
                    Button { text: "Балансировать"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB"; enabled: !ctl.playing; onClicked: ctl.balance(activeTreeId) }
                    Button { text: "Split"; visible: activeTreeType() === "Treap"; enabled: !ctl.playing; onClicked: { pendingAction = "split"; keyDialog.open() } }
                    Button { text: "Merge"; visible: activeTreeType() === "Treap"; enabled: !ctl.playing; onClicked: mergeDialog.open() }
                    Button { text: "Splay"; visible: activeTreeType() === "Splay"; enabled: !ctl.playing; onClicked: { pendingAction = "splay"; keyDialog.open() } }
                    RowLayout { spacing: 0
                        Button { text: "−"; enabled: detailTreeId > 0; onClicked: zoomOut(); Layout.preferredWidth: 36 }
                        Button { text: Math.round(treeScale() * 100) + "%"; enabled: detailTreeId > 0; onClicked: resetZoom(); Layout.preferredWidth: 62 }
                        Button { text: "+"; enabled: detailTreeId > 0; onClicked: zoomIn(); Layout.preferredWidth: 36 }
                    }
                    Button { text: "Вписать"; onClicked: fitCanvas() }
                    Rectangle { visible: ctl.stepCount > 1; Layout.preferredWidth: 1; height: 26; color: line }
                    Label { visible: ctl.stepCount > 1; text: "Кадр " + (ctl.step + 1) + " / " + ctl.stepCount; color: muted; verticalAlignment: Text.AlignVCenter }
                    Button { visible: ctl.stepCount > 1; text: "‹"; enabled: ctl.step > 0; onClicked: ctl.previous(); Layout.preferredWidth: 32 }
                    Button { visible: ctl.stepCount > 1; text: ctl.playing ? "Пауза" : "▶"; onClicked: ctl.playing ? ctl.pause() : ctl.play(); Layout.preferredWidth: ctl.playing ? 70 : 42 }
                    Button { visible: ctl.stepCount > 1; text: "›"; enabled: ctl.step < ctl.stepCount - 1; onClicked: ctl.next(); Layout.preferredWidth: 32 }
                    Button { visible: ctl.stepCount > 1; text: "Пропустить"; enabled: ctl.step < ctl.stepCount - 1; onClicked: ctl.finish() }
                    ComboBox { visible: ctl.stepCount > 1; model: ["0.5x", "1x", "2x", "3x"]; currentIndex: ctl.speed <= 0.5 ? 0 : ctl.speed <= 1 ? 1 : ctl.speed <= 2 ? 2 : 3; onActivated: ctl.speed = Number(currentText.slice(0, -1)); Layout.preferredWidth: 76 }
                }
            }
        }
    }

    Rectangle { anchors.fill: parent; color: paper
        Flickable {
            id: catalogCanvas
            visible: detailTreeId === 0
            anchors.fill: parent
            anchors.margins: 24
            contentWidth: width
            contentHeight: height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            readonly property real cardWidth: 330
            readonly property real cardHeight: 260
            readonly property real cardSpacing: 40
            readonly property real padding: 40
            readonly property int columns: {
                var count = Math.max(1, visualTrees.count)
                var aspect = cardWidth / cardHeight
                var estimate = Math.ceil(Math.sqrt(count * Math.max(1, width)
                    / Math.max(1, height) / aspect))
                return Math.max(1, Math.min(count, estimate))
            }
            readonly property int rows: Math.max(1, Math.ceil(visualTrees.count / columns))
            readonly property real gridWidth: columns * (cardWidth + cardSpacing) - cardSpacing
            readonly property real gridHeight: rows * (cardHeight + cardSpacing) - cardSpacing
            readonly property real catalogScale: Math.min(1,
                Math.max(1, width - 2 * padding) / gridWidth,
                Math.max(1, height - 2 * padding) / gridHeight)

            function catalogCardX(index) {
                return (width - gridWidth * catalogScale) / 2
                    + (index % columns) * (cardWidth + cardSpacing) * catalogScale
            }
            function catalogCardY(index) {
                return (height - gridHeight * catalogScale) / 2
                    + Math.floor(index / columns) * (cardHeight + cardSpacing) * catalogScale
            }
            function fit() {
                cancelFlick()
                contentX = 0
                contentY = 0
            }

            Repeater {
                model: visualTrees
                delegate: Rectangle {
                    visible: detailTreeId === 0; x: catalogCardX(index); y: catalogCardY(index)
                    width: catalogCanvas.cardWidth; height: catalogCanvas.cardHeight
                    scale: catalogCanvas.catalogScale; transformOrigin: Item.TopLeft
                    radius: 18; color: card; border.color: activeTreeId === treeId ? blue : line
                    border.width: activeTreeId === treeId ? 2 : 1; opacity: treeOpacity
                    Behavior on border.color { ColorAnimation { duration: 180 } }
                    Behavior on opacity { NumberAnimation { duration: 320; easing.type: Easing.InOutCubic } }
                    Column { x: 20; y: 16; spacing: 2
                        Text { text: treeType + "  #" + treeId; color: ink; font.pixelSize: 15; font.weight: Font.DemiBold }
                        Text { text: treeKeyCount + " ключей"; color: muted; font.pixelSize: 11 }
                    }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                openCardContext(treeId)
                                return
                            }
                            activeTreeId = treeId
                            detailTreeId = treeId
                            fitCanvas()
                        }
                    }
                }
            }
        }

        Flickable { id: canvas; visible: detailTreeId > 0; anchors.fill: parent; anchors.margins: 24; contentWidth: requiredContentWidth(); contentHeight: requiredContentHeight(); clip: true
            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            onContentWidthChanged: {
                if (pendingZoomCamera) zoomCameraTimer.restart()
                if (fitInProgress) fitCenterTimer.restart()
            }
            onContentHeightChanged: {
                if (pendingZoomCamera) zoomCameraTimer.restart()
                if (fitInProgress) fitCenterTimer.restart()
            }
            onContentXChanged: { if (edgeCanvas.visible) edgeCanvas.requestPaint() }
            onContentYChanged: { if (edgeCanvas.visible) edgeCanvas.requestPaint() }
            WheelHandler {
                id: zoomWheel
                enabled: detailTreeId > 0 && !fitInProgress
                acceptedModifiers: Qt.ControlModifier
                onWheel: function(event) {
                    if (fitInProgress || pinchSuspended) {
                        event.accepted = true
                        return
                    }
                    lastPointerX = event.position.x
                    lastPointerY = event.position.y
                    zoomAt(event.angleDelta.y > 0 ? 1.15 : 1 / 1.15, event.position.x, event.position.y)
                    event.accepted = true
                }
            }
            PinchHandler {
                id: pinchZoom
                enabled: detailTreeId > 0
                target: null
                property real previousScale: 1
                property real anchorX: 0
                property real anchorY: 0
                minimumRotation: 0
                maximumRotation: 0
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onActiveChanged: {
                    if (!active) {
                        pinchWaitingForRelease = false
                        if (!fitInProgress)
                            pinchSuspended = false
                        cameraStableTimer.restart()
                    } else if (!pinchWaitingForRelease) {
                        pinchSuspended = false
                        previousScale = scale
                        anchorX = canvas.width / 2
                        anchorY = canvas.height / 2
                        cameraChanging = true
                        cameraStableTimer.stop()
                    }
                }
                onScaleChanged: {
                    if (!active || fitInProgress || pinchSuspended)
                        return
                    var factor = scale / Math.max(0.01, previousScale)
                    lastPointerX = anchorX
                    lastPointerY = anchorY
                    zoomAt(factor, anchorX, anchorY)
                    previousScale = scale
                }
            }
            Item { width: canvas.contentWidth; height: canvas.contentHeight
                Canvas {
                    id: edgeCanvas
                    visible: false
                    x: canvas.contentX
                    y: canvas.contentY
                    width: canvas.width
                    height: canvas.height
                    z: 1
                    antialiasing: true
                    renderTarget: Canvas.FramebufferObject
                    onPaint: {
                        var context = getContext("2d")
                        context.clearRect(0, 0, width, height)
                        context.lineCap = "round"
                        var origin = viewOriginX()
                        for (var i = 0; i < visualEdges.count; ++i) {
                            var edge = visualEdges.get(i)
                            if (!treeIsRendered(edge.treeId)) continue
                            var x1 = displayX(edge.edgeX1 - origin + 600 + canvasPadding) - canvas.contentX
                            var y1 = displayY(edge.edgeY1 + canvasPadding) - canvas.contentY
                            var x2 = displayX(edge.edgeX2 - origin + 600 + canvasPadding) - canvas.contentX
                            var y2 = displayY(edge.edgeY2 + canvasPadding) - canvas.contentY
                            var length = Math.sqrt((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1))
                            if (length < Math.max(0.8, treeScale())
                                    || Math.max(x1, x2) < 0 || Math.min(x1, x2) > width
                                    || Math.max(y1, y2) < 0 || Math.min(y1, y2) > height)
                                continue
                            context.beginPath()
                            context.moveTo(x1, y1)
                            context.lineTo(x2, y2)
                            context.globalAlpha = edge.edgeOpacity
                    context.strokeStyle = ctl.operation === "split" ? "#d99024" : ctl.operation === "merge" ? "#7d8fe8" : edge.edgeStatus === "removing" ? "#d66b6b" : "#5d7190"
                            context.lineWidth = Math.max(2.2, 3.0 * treeScale())
                            context.stroke()
                        }
                        context.globalAlpha = 1
                    }
                }
                Rectangle { visible: (ctl.operation === "split" || ctl.operation === "complete") && ctl.splitPivot !== "" && splitHasTwoTrees(); x: displayX(splitBoundaryX() + canvasPadding); y: displayY(78 + canvasPadding); z: 7; width: 2 * treeScale(); height: 420 * treeScale(); color: "#e6a23c"; opacity: 0.75
                    Behavior on x { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                }
                Item {
                id: treeScene
                width: canvas.contentWidth
                height: canvas.contentHeight
                // Move and zoom the entire scene with one scene-graph transform.
                x: sceneShiftX + basePivotX() * (1 - treeScale())
                y: sceneShiftY + basePivotY() * (1 - treeScale())
                scale: treeScale()
                transformOrigin: Item.TopLeft
                property real edgeWorldHeight: Math.max(1.8, 2.4 * treeScale()) / treeScale()
                Repeater { model: visualEdges; delegate: Rectangle {
                    visible: treeIsRendered(treeId)
                    antialiasing: true
                    x: edgeX1 - viewOriginX() + 600 + canvasPadding; y: edgeY1 + canvasPadding; z: 1; height: treeScene.edgeWorldHeight
                    width: Math.sqrt(Math.pow(edgeX2 - edgeX1, 2) + Math.pow(edgeY2 - edgeY1, 2))
                    rotation: Math.atan2(edgeY2 - edgeY1, edgeX2 - edgeX1) * 180 / Math.PI
                    transformOrigin: Item.Left; color: ctl.operation === "split" ? "#d99024" : ctl.operation === "merge" ? "#7d8fe8" : edgeStatus === "removing" ? "#d66b6b" : "#5d7190"; opacity: edgeOpacity
                    Behavior on x { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on y { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on width { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on rotation { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on opacity { NumberAnimation { duration: fitInProgress ? 0 : 300; easing.type: Easing.InOutQuad } }
                }}
                Repeater { model: visualNodes; delegate: Rectangle {
                    property var pageKeys: nodeType === "B-tree" ? ("" + key).split(" | ") : []
                    visible: treeIsRendered(treeId)
                    antialiasing: true
                    x: nodeX - viewOriginX() + 600 + canvasPadding - width / 2; y: nodeY + canvasPadding + 18 - height / 2; width: nodeType === "B-tree" ? pageNodeWidth(pageKeys) : Math.max(46, ("" + key).length * 8 + 24); height: nodeType === "B-tree" ? 48 : 36; radius: nodeType === "B-tree" ? 8 : 18; z: 3; color: nodeColor
                    opacity: nodeOpacity
                    scale: nodeScale
                    border.color: nodeStatus === "searching" ? "#a62d2d" : nodeStatus === "moving" ? "#9d3f2d" : ctl.operation === "complete" ? "#72b48a" : "white"
                    border.width: nodeStatus === "searching" || nodeStatus === "moving" || ctl.operation === "complete" ? 3 : 2
                    Behavior on opacity { NumberAnimation { duration: fitInProgress ? 0 : 320; easing.type: Easing.InOutCubic } }
                    Behavior on scale { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on x { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on y { NumberAnimation { duration: geometryAnimationDuration(); easing.type: Easing.InOutCubic } }
                    Behavior on color { ColorAnimation { duration: 520; easing.type: Easing.InOutCubic } }
                    Text { visible: nodeType !== "B-tree"; anchors.centerIn: parent; text: key; color: "white"; font.pixelSize: 13; font.weight: Font.DemiBold }
                    Row {
                        visible: nodeType === "B-tree"
                        anchors.centerIn: parent
                        spacing: 4
                        Repeater { model: pageKeys; delegate: Rectangle {
                            property string pageKey: "" + modelData
                            width: Math.max(38, 12 + ("" + modelData).length * 10)
                            height: 30
                            radius: 5
                            color: "#246b57"
                            border.color: "#bfe8d8"
                            border.width: 1
                            Text { anchors.centerIn: parent; text: pageKey; color: "white"; font.pixelSize: 12; font.weight: Font.DemiBold }
                            MouseArea { anchors.fill: parent; onClicked: { activeTreeId = treeId; activeKey = pageKey; activeNodeX = displayX(nodeX - viewOriginX() + 600 + canvasPadding); activeNodeY = displayY(nodeY + canvasPadding + 18); nodeMenu.open() } }
                        }}
                    }
                    Text { visible: nodeType === "Treap" && priority > 0; anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.bottom; anchors.topMargin: 3; text: "p " + priority; color: muted; font.pixelSize: 10 }
                    MouseArea { anchors.fill: parent; enabled: nodeType !== "B-tree"; onClicked: { activeTreeId = treeId; activeKey = "" + key; activeNodeX = displayX(nodeX - viewOriginX() + 600 + canvasPadding); activeNodeY = displayY(nodeY + canvasPadding + 18); nodeMenu.open() } }
                }}
                }
            }
        }
        Rectangle {
            id: minimap
            visible: detailTreeId > 0 && renderedNodeCount() > 80
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 38
            anchors.bottomMargin: 38
            width: 230
            height: 156
            radius: 12
            z: 20
            color: darkTheme ? "#202631e8" : "#ffffffed"
            border.color: line
            border.width: 1
            Text { text: "Обзор"; anchors.left: parent.left; anchors.top: parent.top; anchors.leftMargin: 10; anchors.topMargin: 7; color: muted; font.pixelSize: 10; z: 2 }
            Canvas {
                id: minimapCanvas
                anchors.fill: parent
                anchors.margins: 8
                anchors.topMargin: 24
                antialiasing: true
                clip: true
                property var bounds: minimapBounds()
                onPaint: {
                    var bounds = minimapCanvas.bounds
                    var context = getContext("2d")
                    context.clearRect(0, 0, width, height)
                    if (!bounds)
                        return
                    var rangeX = Math.max(1, bounds.maxX - bounds.minX)
                    var rangeY = Math.max(1, bounds.maxY - bounds.minY)
                    var mapX = function(raw) { return (raw - bounds.minX) / rangeX * width }
                    var mapY = function(raw) { return (raw - bounds.minY) / rangeY * height }
                    context.lineWidth = 1
                    context.strokeStyle = darkTheme ? "#8294b3" : "#70829e"
                    context.globalAlpha = 0.72
                    for (var i = 0; i < visualEdges.count; ++i) {
                        var edge = visualEdges.get(i)
                        if (!treeIsRendered(edge.treeId)) continue
                        var edgeOrigin = viewOriginX()
                        context.beginPath()
                        context.moveTo(mapX(edge.edgeX1 - edgeOrigin + 600 + canvasPadding), mapY(edge.edgeY1 + canvasPadding))
                        context.lineTo(mapX(edge.edgeX2 - edgeOrigin + 600 + canvasPadding), mapY(edge.edgeY2 + canvasPadding))
                        context.stroke()
                    }
                    context.globalAlpha = 1
                    context.fillStyle = blue
                    for (var n = 0; n < ctl.nodes.length; ++n) {
                        var node = ctl.nodes[n]
                        if (!treeIsRendered(node.treeId)) continue
                        context.beginPath()
                        context.arc(mapX(node.x - viewOriginX() + 600 + canvasPadding), mapY(node.y + canvasPadding), 2.2, 0, 2 * Math.PI)
                        context.fill()
                    }
                }
                Rectangle {
                    property var bounds: minimapCanvas.bounds
                    property real rangeX: bounds ? Math.max(1, bounds.maxX - bounds.minX) : 1
                    property real rangeY: bounds ? Math.max(1, bounds.maxY - bounds.minY) : 1
                    property real visibleLeft: basePivotX() + (canvas.contentX - sceneShiftX - basePivotX()) / treeScale()
                    property real visibleTop: basePivotY() + (canvas.contentY - sceneShiftY - basePivotY()) / treeScale()
                    visible: bounds !== null
                    x: bounds ? (visibleLeft - bounds.minX) / rangeX * minimapCanvas.width : 0
                    y: bounds ? (visibleTop - bounds.minY) / rangeY * minimapCanvas.height : 0
                    width: Math.max(3, canvas.width / treeScale() / rangeX * minimapCanvas.width)
                    height: Math.max(3, canvas.height / treeScale() / rangeY * minimapCanvas.height)
                    color: "transparent"
                    border.color: "#e39b3d"
                    border.width: 2
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        var bounds = minimapBounds()
                        if (!bounds) return
                        focusMinimapPoint(bounds.minX + mouse.x / width * (bounds.maxX - bounds.minX),
                            bounds.minY + mouse.y / height * (bounds.maxY - bounds.minY))
                    }
                }
            }
        }
    }

    Popup { id: treeMenu; modal: true; padding: 20; x: (app.width-width)/2; y: (app.height-height)/2
        background: Rectangle { radius: 18; color: darkTheme ? "#252b35" : "#f7faff"; border.color: darkTheme ? "#4a5566" : "#ffffff"; border.width: 1 }
        ColumnLayout { spacing: 10
            Label { text: "Операции над деревом #" + activeTreeId; color: ink; font.pixelSize: 16; font.weight: Font.DemiBold }
            Label { text: "Выберите действие для текущего дерева"; color: muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            RowLayout {
                Button { text: "Добавить"; enabled: !ctl.playing; onClicked: { treeMenu.close(); pendingAction="add"; keyDialog.open() } }
                Button { text: "Удалить"; enabled: !ctl.playing; onClicked: { treeMenu.close(); pendingAction="remove"; keyDialog.open() } }
            }
            RowLayout {
                Button { text: "Split"; visible: activeTreeType() === "Treap"; enabled: !ctl.playing; onClicked: { treeMenu.close(); pendingAction="split"; keyDialog.open() } }
                Button { text: "Splay"; visible: activeTreeType() === "Splay"; enabled: !ctl.playing; onClicked: { treeMenu.close(); pendingAction="splay"; keyDialog.open() } }
            }
            RowLayout {
                Button { text: "Левый поворот"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB"; enabled: !ctl.playing; onClicked: { ctl.rotate(activeTreeId, activeKey, "left"); treeMenu.close() } }
                Button { text: "Правый поворот"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB"; enabled: !ctl.playing; onClicked: { ctl.rotate(activeTreeId, activeKey, "right"); treeMenu.close() } }
            }
            Button { text: "Балансировать"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB" || activeTreeType() === "Splay"; enabled: !ctl.playing; onClicked: { ctl.balance(activeTreeId); treeMenu.close() } }
            Button { text: "Merge с…"; visible: activeTreeType() === "Treap"; enabled: !ctl.playing; onClicked: { treeMenu.close(); mergeDialog.open() } }
            Button { text: "Преобразовать в…"; enabled: !ctl.playing; onClicked: { treeMenu.close(); convertDialog.open() } }
        }
    }
    Popup { id: cardMenu; modal: true; padding: 18; x: (app.width-width)/2; y: (app.height-height)/2
        property int treeId: 0
        background: Rectangle { radius: 18; color: darkTheme ? "#252b35" : "#f7faff"; border.color: darkTheme ? "#4a5566" : "#ffffff"; border.width: 1 }
        ColumnLayout { spacing: 9
            Label { text: "Дерево #" + cardMenu.treeId; color: ink; font.pixelSize: 16; font.weight: Font.DemiBold }
            Label { text: "Контекстные действия для карточки"; color: muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Button { text: "Открыть дерево"; enabled: cardMenu.treeId > 0; onClicked: { cardMenu.close(); detailTreeId = cardMenu.treeId; activeTreeId = cardMenu.treeId; fitCanvas() } }
            Button { text: "Преобразовать в другой тип"; enabled: cardMenu.treeId > 0 && !ctl.playing; onClicked: { cardMenu.close(); activeTreeId = cardMenu.treeId; convertDialog.open() } }
        }
    }
    Popup { id: nodeMenu; modal: true; padding: 18; x: Math.min(app.width-width-18, Math.max(18, activeNodeX + canvas.x - canvas.contentX + 42)); y: Math.min(app.height-height-18, Math.max(18, activeNodeY + canvas.y - canvas.contentY - 12))
        background: Rectangle { radius: 18; color: darkTheme ? "#252b35" : "#f7faff"; border.color: darkTheme ? "#4a5566" : "#ffffff"; border.width: 1 }
        ColumnLayout { spacing: 9
            Label { text: "Вершина " + activeKey; color: ink; font.pixelSize: 16; font.weight: Font.DemiBold }
            Label { text: "Операции применяются к выбранной вершине"; color: muted; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            Button { text: "Splay этой вершины"; visible: activeTreeType() === "Splay"; enabled: !ctl.playing; onClicked: { ctl.splay(activeTreeId, activeKey); nodeMenu.close() } }
            RowLayout {
                visible: activeTreeType() === "Treap"
                Button { text: "Split этой вершины"; enabled: !ctl.playing; onClicked: { ctl.split(activeTreeId, activeKey); nodeMenu.close() } }
                Button { text: "Merge"; enabled: !ctl.playing; onClicked: { nodeMenu.close(); mergeDialog.open() } }
            }
            RowLayout {
                Button { text: "Левый поворот"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB"; enabled: !ctl.playing; onClicked: { ctl.rotate(activeTreeId, activeKey, "left"); nodeMenu.close() } }
                Button { text: "Правый поворот"; visible: activeTreeType() === "AVL" || activeTreeType() === "RB"; enabled: !ctl.playing; onClicked: { ctl.rotate(activeTreeId, activeKey, "right"); nodeMenu.close() } }
            }
            Button { text: activeTreeType() === "B-tree" ? "Удалить ключ" : "Удалить вершину"; enabled: !ctl.playing; onClicked: { ctl.remove(activeTreeId, activeKey); nodeMenu.close() } }
            Rectangle { Layout.fillWidth: true; height: 1; color: line; visible: ctl.stepCount > 1 }
            Label { text: "Кадр " + (ctl.step + 1) + " / " + ctl.stepCount; color: muted; visible: ctl.stepCount > 1 }
            RowLayout { visible: ctl.stepCount > 1
                Button { text: "‹"; enabled: ctl.step > 0; onClicked: ctl.previous() }
                Button { text: ctl.playing ? "Пауза" : "Продолжить"; onClicked: ctl.playing ? ctl.pause() : ctl.play() }
                Button { text: "›"; enabled: ctl.step < ctl.stepCount - 1; onClicked: ctl.next() }
            }
        }
    }
    Dialog { id: randomDialog; width: 400; x: (app.width-width)/2; y: (app.height-height)/2; title: "Вставить случайные ключи"; modal: true
        background: Rectangle { color: darkTheme ? "#252b35" : "#ffffff"; border.color: darkTheme ? "#4a5566" : "#d9e0eb"; border.width: 1; radius: 4 }
        header: Label { text: randomDialog.title; color: darkTheme ? "#f3f5f8" : "#28344a"; font.pixelSize: 16; font.weight: Font.DemiBold; padding: 8; background: Rectangle { color: darkTheme ? "#252b35" : "#ffffff" } }
        footer: Rectangle { implicitHeight: 56; color: darkTheme ? "#252b35" : "#ffffff"; RowLayout { anchors.fill: parent; anchors.margins: 8; spacing: 8; Item { Layout.fillWidth: true } Button { text: "Cancel"; onClicked: randomDialog.reject() } Button { text: "OK"; onClicked: randomDialog.accept() } } }
        onAccepted: { ctl.insertRandom(activeTreeId, Number(randomCount.text), randomMin.text, randomMax.text) }
        contentItem: ColumnLayout { spacing: 8
            Label { text: "Количество вершин, которые будут добавлены"; color: ink; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            TextField { id: randomCount; text: "10"; color: darkTheme ? "#f3f5f8" : "#28344a"; placeholderText: "Количество"; placeholderTextColor: muted; inputMethodHints: Qt.ImhDigitsOnly; background: Rectangle { color: darkTheme ? "#1c212a" : "#ffffff"; border.color: darkTheme ? "#59677d" : "#c6cfdd"; radius: 3 } }
            Label { text: "Минимальное значение ключа"; color: muted }
            TextField { id: randomMin; text: "0"; color: darkTheme ? "#f3f5f8" : "#28344a"; placeholderText: "Минимум"; placeholderTextColor: muted; background: Rectangle { color: darkTheme ? "#1c212a" : "#ffffff"; border.color: darkTheme ? "#59677d" : "#c6cfdd"; radius: 3 } }
            Label { text: "Максимальное значение ключа"; color: muted }
            TextField { id: randomMax; text: "999999999999"; color: darkTheme ? "#f3f5f8" : "#28344a"; placeholderText: "Максимум"; placeholderTextColor: muted; background: Rectangle { color: darkTheme ? "#1c212a" : "#ffffff"; border.color: darkTheme ? "#59677d" : "#c6cfdd"; radius: 3 } }
        }
    }
    Dialog { id: keyDialog; width: 380; x: (app.width-width)/2; y: (app.height-height)/2; title: pendingAction === "add" ? "Добавить вершину" : pendingAction === "remove" ? "Удалить вершину" : pendingAction === "split" ? "Split по ключу" : "Splay ключа"; modal: true; standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: applyAction()
        contentItem: ColumnLayout { spacing: 8
            Label { text: pendingAction === "add" ? "Ключ новой вершины" : pendingAction === "remove" ? "Ключ удаляемой вершины" : pendingAction === "split" ? "Граница разделения Treap" : "Ключ вершины для операции Splay"; color: ink; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            TextField { id: keyField; Layout.fillWidth: true; placeholderText: "Введите целое число"; selectByMouse: true; onAccepted: applyAction() }
        }
    }
    Dialog { id: convertDialog; width: 360; x: (app.width-width)/2; y: (app.height-height)/2; title: "Преобразовать дерево"; modal: true; standardButtons: Dialog.Ok | Dialog.Cancel
        property string targetType: "AVL"
        property int targetDegree: 2
        onOpened: { var types = conversionTypes(); targetType = types.length > 0 ? types[0] : "AVL" }
        onAccepted: { ctl.convert(activeTreeId, targetType, targetDegree) }
        contentItem: ColumnLayout { spacing: 8
            Label { text: "Выберите тип нового дерева. Для B-tree дополнительно задаётся минимальная степень t."; color: ink; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            ComboBox { id: conversionTypeBox; Layout.fillWidth: true; model: conversionTypes(); onCurrentTextChanged: convertDialog.targetType = currentText }
            RowLayout { visible: convertDialog.targetType === "B-tree"; Layout.fillWidth: true; Label { text: "Минимальная степень t"; color: muted } Item { Layout.fillWidth: true } SpinBox { from: 2; to: 8; value: convertDialog.targetDegree; onValueChanged: convertDialog.targetDegree = value } }
        }
    }
    Dialog { id: mergeDialog; width: 360; x: (app.width-width)/2; y: (app.height-height)/2; title: "Объединить с деревом"; modal: true; standardButtons: Dialog.Ok | Dialog.Cancel
        property int otherId: 0
        onAccepted: if (otherId > 0 && otherId !== activeTreeId) ctl.merge(activeTreeId, otherId)
        contentItem: ColumnLayout { spacing: 8
            Label { text: "Merge объединяет два Treap с непересекающимися диапазонами ключей."; color: ink; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            ComboBox { Layout.fillWidth: true; model: treapTrees(); textRole: "type"; delegate: ItemDelegate { width: parent.width; text: modelData.type + "  ·  #" + modelData.id; onClicked: { mergeDialog.otherId = modelData.id; mergeDialog.accept() } } }
        }
    }
}
