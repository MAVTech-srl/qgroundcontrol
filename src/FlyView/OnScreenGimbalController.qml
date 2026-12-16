import QtQuick

import QGroundControl
import QGroundControl.Controls

Item {
    id: rootItem
    anchors.fill: parent

    required property bool cameraTrackingEnabled

    property var _activeVehicle: QGroundControl.multiVehicleManager.activeVehicle
    property var _gimbalController: _activeVehicle ? _activeVehicle.gimbalController : undefined
    property var _activeGimbal: _gimbalController ? _gimbalController.activeGimbal : undefined
    property var _payload: _activeVehicle ? _activeVehicle.payloadManager.activePayload : undefined
    property bool _gimbalAvailable: (_payload && _payload.supportsAttitude) || _activeGimbal != undefined
    property var _gimbalControllerSettings: QGroundControl.settingsManager.gimbalControllerSettings
    property bool _shouldProcessClicks: _gimbalControllerSettings.enableOnScreenControl.value && _gimbalAvailable && !cameraTrackingEnabled ? true : false

    property real _mouseX: 0
    property real _mouseY: 0
    property real _dragStartNormX: 0
    property real _dragStartNormY: 0

    function _toNormX(mouseX) { return  ((mouseX / width)  * 2) - 1 }
    function _toNormY(mouseY) { return -((mouseY / height) * 2) + 1 }

    function mouseClicked(mouseX, mouseY) {
        if (!_shouldProcessClicks) {
            return
        }
        if (_gimbalControllerSettings.clickAndDrag.rawValue) {
            return
        }
        if (rootItem._gimbalAvailable) {
            (_payload && _payload.supportsAttitude) ? _payload.onScreenControl(_toNormX(mouseX), _toNormY(mouseY), true, false) :
                       _gimbalController.gimbalOnScreenControl(_toNormX(mouseX), _toNormY(mouseY), true, false, false)
        }
    }

    function mouseDragStart(mouseX, mouseY) {
        if (!_shouldProcessClicks) {
            return
        }
        if (!_gimbalControllerSettings.clickAndDrag.rawValue) {
            return
        }
        _mouseX = mouseX
        _mouseY = mouseY
        _dragStartNormX = _toNormX(mouseX)
        _dragStartNormY = _toNormY(mouseY)
        sendRateTimer.start()
    }

    function mouseDragPositionChanged(mouseX, mouseY) {
        _mouseX = mouseX
        _mouseY = mouseY
    }

    function mouseDragEnd() {
        sendRateTimer.stop()
    }

    Timer {
        id: sendRateTimer
        interval: 100
        repeat: true
        onTriggered: {
            if (rootItem._gimbalAvailable) {
                var dx = rootItem._toNormX(rootItem._mouseX) - rootItem._dragStartNormX
                var dy = rootItem._toNormY(rootItem._mouseY) - rootItem._dragStartNormY
                if (_payload && _payload.supportsAttitude) {
                    _payload.onScreenControl(dx, dy, false, true)
                } else {
                    _gimbalController.gimbalOnScreenControl(dx, dy, false, true, true)
                }
            }
        }
    }
}
