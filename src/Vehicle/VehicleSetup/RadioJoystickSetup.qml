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

    readonly property var channelLabels: [qsTr("Unassigned"), ...joystick.channelLabels]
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
            id: assignments
            Layout.fillWidth: true

            readonly property bool buttons: tabs.currentIndex === 1
            readonly property var mappings: buttons ? root.joystick.buttonMappings : root.joystick.axisMappings

            Repeater {
                model: assignments.buttons ? root.joystick.buttonActionTitles : [qsTr("Gimbal pitch"), qsTr("Gimbal yaw")]

                RowLayout {
                    id: actionRow
                    required property int index
                    required property string modelData
                    spacing: ScreenTools.defaultFontPixelWidth * 2

                    QGCLabel {
                        Layout.preferredWidth: ScreenTools.defaultFontPixelWidth * 18
                        text: actionRow.modelData
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: 2

                        RowLayout {
                            id: inputRow
                            required property int index
                            readonly property int mapping: assignments.mappings[actionRow.index * 2 + index] ?? 0
                            spacing: ScreenTools.defaultFontPixelWidth

                            function setMapping(channel, inverted) {
                                if (assignments.buttons)
                                    root.joystick.setButtonMapping(actionRow.index, index, channel, inverted)
                                else
                                    root.joystick.setAxisMapping(actionRow.index, index, channel, inverted)
                            }

                            QGCComboBox {
                                model: root.channelLabels
                                currentIndex: Math.abs(inputRow.mapping)
                                onActivated: (channel) => inputRow.setMapping(channel, inputRow.mapping < 0)
                            }

                            QGCCheckBox {
                                text: assignments.buttons ? qsTr("Active low") : qsTr("Reverse")
                                checked: inputRow.mapping < 0
                                enabled: inputRow.mapping !== 0
                                onClicked: inputRow.setMapping(Math.abs(inputRow.mapping), checked)
                            }
                        }
                    }
                }
            }
        }
    }

    RemoteControlChannelMonitor {
        Layout.fillWidth: true
        twoColumn: true
        channelCount: channelValues.length
        channelValues: root.joystick.channelValues
        channelValueMin: 1000
        channelValueMax: 2000
    }
}
