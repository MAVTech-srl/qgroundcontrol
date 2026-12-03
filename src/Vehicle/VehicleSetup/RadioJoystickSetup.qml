pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.FactControls
import QGroundControl.VehicleSetup

ColumnLayout {
    id: root

    required property RadioJoystick joystick
    required property bool vehicleArmed

    readonly property var axisChannelLabels: [qsTr("Unassigned"), ...joystick.channelLabels]
    spacing: ScreenTools.defaultFontPixelHeight / 2

    RowLayout {
        QGCCheckBox {
            text: qsTr("Enable radio joystick")
            checked: root.joystick.enabled
            enabled: root.joystick.enabled || (root.joystick.inputAvailable && !root.vehicleArmed)
            onClicked: root.joystick.enabled = checked
        }

        QGCLabel {
            text: root.joystick.inputAvailable ? qsTr("RC channels live") : qsTr("Waiting for RC channels")
        }
    }

    Flow {
        Layout.fillWidth: true
        Layout.preferredWidth: 0
        spacing: ScreenTools.defaultFontPixelWidth

        Repeater {
            model: root.joystick.channelValues

            QGCLabel {
                required property int index
                required property int modelData
                text: qsTr("%1: %2").arg(root.joystick.channelLabels[index]).arg(modelData)
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        enabled: !root.vehicleArmed

        LabelledFactTextField {
            label: qsTr("Gimbal speed")
            fact: QGroundControl.settingsManager.gimbalControllerSettings.joystickButtonsSpeed
        }

        QGCTabBar {
            id: tabs
            Layout.fillWidth: true

            QGCTabButton { text: qsTr("Axes") }
            QGCTabButton { text: qsTr("Buttons") }
        }

        ColumnLayout {
            visible: tabs.currentIndex === 0

            Repeater {
                model: [
                    { "label": qsTr("Gimbal pitch"), "pitch": true },
                    { "label": qsTr("Gimbal yaw"), "pitch": false }
                ]

                RowLayout {
                    id: axisRow
                    required property var modelData
                    readonly property int channel: modelData.pitch ? root.joystick.pitchChannel : root.joystick.yawChannel
                    readonly property bool reversed: modelData.pitch ? root.joystick.pitchReversed : root.joystick.yawReversed

                    QGCLabel {
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 14
                        text: axisRow.modelData.label
                    }

                    QGCComboBox {
                        model: root.axisChannelLabels
                        currentIndex: axisRow.channel
                        onActivated: (index) => root.joystick.setAxisMapping(axisRow.modelData.pitch, index, axisRow.reversed)
                    }

                    QGCCheckBox {
                        text: qsTr("Reverse")
                        checked: axisRow.reversed
                        enabled: axisRow.channel > 0
                        onClicked: root.joystick.setAxisMapping(axisRow.modelData.pitch, axisRow.channel, checked)
                    }
                }
            }
        }

        JoystickComponentButtons {
            Layout.fillWidth: true
            joystick: root.joystick
            controller: null
            radioInput: true
            visible: tabs.currentIndex === 1
        }
    }
}
