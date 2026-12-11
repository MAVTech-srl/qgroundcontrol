import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FactControls

Item {
    id:             control
    objectName:     "toolbar_payloadIndicator"
    anchors.top:    parent.top
    anchors.bottom: parent.bottom
    width:          payloadIndicatorRow.width

    property bool   showIndicator:              !!payload && payload.isNetwork && !!activeVehicle && !(activeVehicle.gimbalController && activeVehicle.gimbalController.activeGimbal)

    property var    activeVehicle:              QGroundControl.multiVehicleManager.activeVehicle
    property var    payload:                    activeVehicle ? activeVehicle.payloadManager.activePayload : null
    property bool   multiPayloadSetup:          false
    property bool   joystickButtonsAvailable:   activeVehicle ? joystickManager.activeJoystickEnabledForActiveVehicle : false
    property bool   showAzimuth:                QGroundControl.settingsManager.gimbalControllerSettings.toolbarIndicatorShowAzimuth.rawValue

    property var    margins:                    ScreenTools.defaultFontPixelWidth
    property var    panelRadius:                ScreenTools.defaultFontPixelWidth * 0.5
    property var    buttonHeight:               height * 1.6
    property var    squareButtonPadding:        ScreenTools.defaultFontPixelWidth
    property var    separatorHeight:            buttonHeight * 0.9
    property var    settingsPanelVisible:       false

    property var _gimbalControllerSettings: QGroundControl.settingsManager.gimbalControllerSettings

    function logVisibility(reason) {
        console.info("[PayloadIndicator] " + reason
                     + " activeVehicle=" + !!activeVehicle
                     + " payloadManager=" + !!(activeVehicle && activeVehicle.payloadManager)
                     + " payload=" + !!payload
                     + " available=" + (payload ? payload.available : false)
                     + " isNetwork=" + (payload ? payload.isNetwork : false)
                     + " name=" + (payload ? payload.name : "")
                     + " mavlinkGimbal=" + !!(activeVehicle && activeVehicle.gimbalController && activeVehicle.gimbalController.activeGimbal)
                     + " showIndicator=" + showIndicator)
    }

    onPayloadChanged: logVisibility("payload changed")
    onShowIndicatorChanged: logVisibility("showIndicator changed")
    Component.onCompleted: logVisibility("completed")

    QGCPalette { id: qgcPal }

    Row {
        id:             payloadIndicatorRow
        anchors.top:    parent.top
        anchors.bottom: parent.bottom
        spacing:        ScreenTools.defaultFontPixelWidth / 2

        ColumnLayout {
            Layout.fillHeight: true
            spacing: 0
            visible: payload && payload.supportsZoom

            QGCLabel {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Zoom")
                font.pointSize: ScreenTools.smallFontPointSize
            }

            QGCSlider {
                objectName: "payloadIndicator_zoomSlider"
                Layout.alignment: Qt.AlignHCenter
                Layout.fillHeight: true
                orientation: Qt.Vertical
                to: 100
                from: 0
                value: payload && Number.isFinite(payload.zoomLevel) ? payload.zoomLevel : 0
                live: true
                onMoved: {
                    if (payload) {
                        payload.setZoomLevel(value)
                    }
                }
            }
        }

        Column {
            anchors.top:    parent.top
            anchors.bottom: parent.bottom
            spacing:        0

            QGCColoredImage {
                id:                      payloadIndicatorIcon
                anchors.horizontalCenter: parent.horizontalCenter
                width:                   height
                height:                  multiPayloadSetup ? parent.height - payloadIdLabel.contentHeight : parent.height
                source:                  "/res/CameraGimbal.png"
                fillMode:                Image.PreserveAspectFit
                sourceSize.height:       height
                color:                   qgcPal.text
            }

            QGCLabel {
                id:                       payloadIdLabel
                anchors.horizontalCenter: parent.horizontalCenter
                font.pointSize:           ScreenTools.smallFontPointSize
                text:                     payload ? payload.name : ""
                color:                    qgcPal.text
                visible:                  multiPayloadSetup
            }
        }

        GridLayout {
            anchors.verticalCenter:  parent.verticalCenter
            columns:                 2
            rows:                    2
            rowSpacing:              0
            columnSpacing:           margins / 2

            QGCLabel {
                id:                     statusLabel
                font.pointSize:         ScreenTools.smallFontPointSize
                text:                   (payload && payload.retracted) ? qsTr("Retracted") : (payload && payload.yawLock ? qsTr("Yaw locked") : qsTr("Yaw follow"))
                color:                  qgcPal.text
                Layout.columnSpan:      2
                Layout.alignment:       Qt.AlignHCenter
            }
            QGCLabel {
                id:             pitchLabel
                font.pointSize: ScreenTools.smallFontPointSize
                text:           (payload && Number.isFinite(payload.pitch)) ? (qsTr("P: ") + payload.pitch.toFixed(1)) : ""
                color:          qgcPal.text
            }
            QGCLabel {
                id:             panLabel
                font.pointSize: ScreenTools.smallFontPointSize
                text:           payload ?
                                    (showAzimuth ?
                                        (Number.isFinite(payload.absoluteYaw) ? qsTr("Az: ") + ("000" + Math.round(payload.absoluteYaw)).slice(-3) : "") :
                                        (Number.isFinite(payload.bodyYaw) ? qsTr("Y: ") + payload.bodyYaw.toFixed(1) : "")) :
                                    ""
                color:          qgcPal.text
            }
        }
    }

    MouseArea {
        anchors.fill:   parent
        onClicked:      mainWindow.showIndicatorDrawer(payloadPopup, control)
    }

    Component {
        id: payloadPopup

        ToolIndicatorPage {
            showExpand:         true
            waitForParameters:  false
            contentComponent:   payloadContentComponent
            expandedComponent:  payloadExpandedComponent
        }
    }

    Component {
        id: payloadContentComponent

        ColumnLayout {
            spacing: ScreenTools.defaultFontPixelWidth / 2

            SettingsGroupLayout {
                heading: qsTr("Active Gimbal")
                visible: multiPayloadSetup

                QGCComboBox {
                    id:                     payloadSelectorCombo
                    Layout.fillWidth:       true
                    visible:                multiPayloadSetup
                    model:                  payload ? [ qsTr("Payload %1").arg(payload.name) ] : []
                    currentIndex:           -1
                }
            }

            SettingsGroupLayout {
                heading:        qsTr("Commands")
                showDividers:   false

                QGCButton {
                    Layout.fillWidth:   true
                    text:               payload && payload.yawLock ? qsTr("Yaw Follow") : qsTr("Yaw Lock")
                    visible:            payload && payload.supportsYawLock
                    onClicked: {
                        if (payload) {
                            payload.setYawLock(!payload.yawLock)
                            mainWindow.closeIndicatorDrawer()
                        }
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Center")
                    enabled:            payload && payload.supportsAttitude
                    onClicked: {
                        if (payload) {
                            payload.center()
                            mainWindow.closeIndicatorDrawer()
                        }
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Tilt 90")
                    enabled:            payload && payload.supportsAttitude
                    onClicked: {
                        if (payload) {
                            payload.setAttitude(-90, 0)
                            mainWindow.closeIndicatorDrawer()
                        }
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Point Home")
                    enabled:            false
                    onClicked: {
                        mainWindow.closeIndicatorDrawer()
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               qsTr("Retract")
                    visible:            payload && payload.supportsRetract
                    onClicked: {
                        if (payload) {
                            payload.setRetract(true)
                            mainWindow.closeIndicatorDrawer()
                        }
                    }
                }

                QGCButton {
                    Layout.fillWidth:   true
                    text:               payload && payload.haveControl ? qsTr("Release Control") : qsTr("Acquire Control")
                    visible:            payload && payload.supportsAcquireControl &&
                                        _gimbalControllerSettings.toolbarIndicatorShowAcquireReleaseControl.rawValue
                    onClicked:          mainWindow.closeIndicatorDrawer()
                }
            }
        }
    }

    Component {
        id: payloadExpandedComponent

        ColumnLayout {
            spacing: ScreenTools.defaultFontPixelWidth / 2

            SettingsGroupLayout {
                heading:        qsTr("On-Screen Control")
                showDividers:   false

                FactCheckBoxSlider {
                    id:                 enableOnScreenControlCheckbox
                    Layout.fillWidth:   true
                    text:               qsTr("Enabled")
                    fact:               _gimbalControllerSettings.enableOnScreenControl
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Click and drag")
                    fact:               _gimbalControllerSettings.clickAndDrag
                    visible:            enableOnScreenControlCheckbox.checked
                }

                LabelledFactTextField {
                    label:      qsTr("Horizontal FOV")
                    fact:       _gimbalControllerSettings.cameraHFov
                    visible:    enableOnScreenControlCheckbox.checked && !_gimbalControllerSettings.clickAndDrag.rawValue
                }

                LabelledFactTextField {
                    label:      qsTr("Vertical FOV")
                    fact:       _gimbalControllerSettings.cameraVFov
                    visible:    enableOnScreenControlCheckbox.checked && !_gimbalControllerSettings.clickAndDrag.rawValue
                }

                LabelledFactTextField {
                    label:      qsTr("Max speed")
                    fact:       _gimbalControllerSettings.cameraSlideSpeed
                    visible:    enableOnScreenControlCheckbox.checked && _gimbalControllerSettings.clickAndDrag.rawValue
                }
            }

            SettingsGroupLayout {
                heading:        qsTr("Zoom speed")
                showDividers:   false

                LabelledFactTextField {
                    label:      qsTr("Max speed (min zoom)")
                    fact:       _gimbalControllerSettings.zoomMaxSpeed
                }

                LabelledFactTextField {
                    label:      qsTr("Min speed (max zoom)")
                    fact:       _gimbalControllerSettings.zoomMinSpeed
                }
            }

            SettingsGroupLayout {
                LabelledFactTextField {
                    label:      qsTr("Joystick buttons speed:")
                    fact:       _gimbalControllerSettings.joystickButtonsSpeed
                    enabled:    (joystickButtonsAvailable || (activeVehicle && activeVehicle.payloadManager?.radioJoystick?.enabled)) &&
                                _gimbalControllerSettings.userVisible
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Show gimbal Azimuth indicator in map")
                    fact:               _gimbalControllerSettings.showAzimuthIndicatorOnMap
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Use Azimuth instead of local yaw on top toolbar indicator")
                    fact:               _gimbalControllerSettings.toolbarIndicatorShowAzimuth
                }

                FactCheckBoxSlider {
                    Layout.fillWidth:   true
                    text:               qsTr("Show Acquire/Release control button")
                    fact:               _gimbalControllerSettings.toolbarIndicatorShowAcquireReleaseControl
                }
            }
        }
    }
}
