import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.VehicleSetup
import QGroundControl.FactControls

ColumnLayout {
    spacing: ScreenTools.defaultFontPixelHeight / 2

    required property var joystick
    required property var controller
    property bool radioInput: false

    property int _maxButtons: 64

    QGCLabel {
        Layout.preferredWidth: parent.width
        wrapMode: Text.WordWrap
        text: qsTr("Multiple buttons that have the same action must be pressed simultaneously to invoke the action.")
        visible: !radioInput
    }

    RowLayout {
        id: buttonAssignmentRow
        spacing: ScreenTools.defaultFontPixelWidth

        property int selectedButtonIndex: 0
        property var _assignedButtonModel: assignedButtonModel

        function _rebuildAssignedButtonModel() {
            assignedButtonModel.clear()
            let buttonActions = joystick.buttonActions
            for (let i = 0; i < joystick.buttonCount; i++) {
                if (buttonActions[i] !== joystick.buttonActionNone) {
                    const buttonName = radioInput ? joystick.channelLabels[i] : String(i)
                    assignedButtonModel.append({ "buttonName": buttonName, "buttonAction": buttonActions[i],
                                                 "repeat": !radioInput && joystick.getButtonRepeat(i) })
                }
            }
        }

        Component.onCompleted: _rebuildAssignedButtonModel()
        Connections {
            target: joystick
            function onButtonActionsChanged() {
                buttonAssignmentRow._rebuildAssignedButtonModel()
                buttonActionCombo._findCurrentButtonAction()
                buttonAssignmentRow._updateActiveLow()
            }
        }

        function _updateActiveLow() {
            if (radioInput)
                activeLowCheck.checked = joystick.buttonActiveLow(selectedButtonIndex)
        }

        ListModel {
            id: assignedButtonModel
        }

        QGCComboBox {
            id: buttonIndexCombo
            model: radioInput ? joystick.channelLabels : joystick.buttonCount

            onActivated: (index) => { buttonAssignmentRow.selectedButtonIndex = index }
        }

        QGCComboBox {
            id: buttonActionCombo
            model: joystick.assignableActionTitles
            sizeToContents: true

            onActivated: (index) => { joystick.setButtonAction(buttonAssignmentRow.selectedButtonIndex, textAt(index)) }

            function _findCurrentButtonAction() {
                let buttonActionIndex = find(joystick.buttonActions[buttonAssignmentRow.selectedButtonIndex])
                if (buttonActionIndex < 0) {
                    buttonActionIndex = 0
                }
                currentIndex = buttonActionIndex
            }

            Component.onCompleted: _findCurrentButtonAction()
            Connections {
                target: buttonAssignmentRow
                function onSelectedButtonIndexChanged() {
                    buttonActionCombo._findCurrentButtonAction()
                    buttonAssignmentRow._updateActiveLow()
                }
            }
        }

        QGCCheckBox {
            text: qsTr("Repeat")
            visible: !radioInput
            checked: !radioInput && joystick.getButtonRepeat(buttonAssignmentRow.selectedButtonIndex)
            enabled: !radioInput && buttonActionCombo.currentIndex !== -1 &&
                     Boolean(joystick.assignableActions.get(buttonActionCombo.currentIndex)?.canRepeat)

            onClicked: {
                joystick.setButtonRepeat(buttonAssignmentRow.selectedButtonIndex, checked)
                buttonAssignmentRow._rebuildAssignedButtonModel()
            }
        }
    }

    QGCCheckBox {
        id: activeLowCheck
        visible: radioInput
        text: qsTr("Pressed when channel is low")

        Component.onCompleted: buttonAssignmentRow._updateActiveLow()
        onClicked: joystick.setButtonActiveLow(buttonAssignmentRow.selectedButtonIndex, checked)
    }

    GridLayout {
        rows: buttonAssignmentRow._assignedButtonModel.count
        columnSpacing: ScreenTools.defaultFontPixelWidth
        rowSpacing: 0
        flow: GridLayout.TopToBottom

        Repeater {
            model: buttonAssignmentRow._assignedButtonModel
            QGCLabel { text: buttonName }
        }
        Repeater {
            model: buttonAssignmentRow._assignedButtonModel
            QGCLabel { text: buttonAction }
        }
        Repeater {
            model: buttonAssignmentRow._assignedButtonModel
            QGCLabel { text: repeat ? "Repeat" : "" }
        }
    }

    /*Column {
        id:         buttonCol
        Layout.fillWidth: true
        visible:    globals.activeVehicle.supports.jsButton
        spacing:    ScreenTools.defaultFontPixelHeight / 3

        Row {
            spacing: ScreenTools.defaultFontPixelWidth
            QGCLabel {
                horizontalAlignment: Text.AlignHCenter
                width: ScreenTools.defaultFontPixelHeight * 1.5
                text: qsTr("#")
            }
            QGCLabel {
                width: ScreenTools.defaultFontPixelWidth * 26
                text: qsTr("Function: ")
            }
            QGCLabel {
                width: ScreenTools.defaultFontPixelWidth * 26
                visible: globals.activeVehicle.supports.jsButton
                text: qsTr("Shift Function: ")
            }
        }
        Repeater {
            id: jsButtonActionRepeater
            model: joystick ? Math.min(joystick.buttonCount, _maxButtons) : 0

            Row {
                spacing: ScreenTools.defaultFontPixelWidth
                visible: globals.activeVehicle.supports.jsButton
                property var parameterName: `BTN${index}_FUNCTION`
                property var parameterShiftName: `BTN${index}_SFUNCTION`
                property bool hasFirmwareSupport: controller.parameterExists(-1, parameterName)

                property bool pressed
                property var currentAssignableAction: joystick ? joystick.assignableActions.get(buttonActionCombo.currentIndex) : null

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: ScreenTools.defaultFontPixelHeight * 1.5
                    height: width
                    border.width: 1
                    border.color: qgcPal.text
                    color: pressed ? qgcPal.buttonHighlight : qgcPal.button


                    QGCLabel {
                        anchors.fill: parent
                        color: pressed ? qgcPal.buttonHighlightText : qgcPal.buttonText
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: modelData
                    }
                }

                QGCComboBox {
                    id: buttonActionCombo
                    width: ScreenTools.defaultFontPixelWidth * 26
                    property Fact fact: controller.parameterExists(-1, parameterName) ? controller.getParameterFact(-1, parameterName) : null
                    property Fact fact_shift: controller.parameterExists(-1, parameterShiftName) ? controller.getParameterFact(-1, parameterShiftName) : null
                    property var factOptions: fact ? fact.enumStrings : [];
                    property var qgcActions: joystick.assignableActionTitles.filter(
                        function (s) {
                            return [
                                s.includes("Camera"),
                                s.includes("Stream"),
                                s.includes("Stream"),
                                s.includes("Zoom"),
                                s.includes("Gimbal"),
                                s.includes("No Action")
                            ].some(Boolean)
                        }
                    )

                    model: [...qgcActions, ...factOptions]
                    property var isFwAction: currentIndex >= qgcActions.length
                    sizeToContents: true

                    function _findCurrentButtonAction() {
                        // Find the index in the dropdown of the current action, checks FW and QGC actions
                        if (joystick) {
                            if (fact && fact.value > 0) {
                                // This is a firmware function
                                currentIndex = qgcActions.length + fact.enumIndex
                                // For sanity reasons, make sure qgc is set to "no action" if the firmware is set to do something
                                joystick.setButtonAction(modelData, "No Action")
                            } else {
                                // If there is not firmware function, check QGC ones
                                currentIndex = find(joystick.buttonActions[modelData])
                            }
                        }
                    }

                    Component.onCompleted: _findCurrentButtonAction()
                    onModelChanged: _findCurrentButtonAction()
                    onActivated: function (optionIndex) {
                        var func = textAt(optionIndex)
                        if (factOptions.indexOf(func) > -1) {
                            // This is a FW action, set parameter to the action and set QGC's handler to No Action
                            fact.enumStringValue = func
                            joystick.setButtonAction(modelData, "No Action")
                        } else {
                            // This is a QGC action, set parameters to Disabled and QGC to the desired action
                            joystick.setButtonAction(modelData, func)
                            fact.value = 0
                            fact_shift.value = 0
                        }
                    }
                }
                QGCCheckBox {
                    id: repeatCheck
                    text: qsTr("Repeat")
                    enabled: currentAssignableAction && joystick.calibrated && currentAssignableAction.canRepeat
                    visible: !globals.activeVehicle.supports.jsButton

                    onClicked: {
                        joystick.setButtonRepeat(modelData, checked)
                    }
                    Component.onCompleted: {
                        if (joystick) {
                            checked = joystick.getButtonRepeat(modelData)
                        }
                    }
                    anchors.verticalCenter: parent.verticalCenter
                }
                Item {
                    width: ScreenTools.defaultFontPixelWidth * 2
                    height: 1
                }

                FactComboBox {
                    id: shiftJSButtonActionCombo
                    width: ScreenTools.defaultFontPixelWidth * 26
                    fact: controller.parameterExists(-1, parameterShiftName) ? controller.getParameterFact(-1, parameterShiftName) : null;
                    indexModel: false
                    visible: buttonActionCombo.isFwAction
                    sizeToContents: true
                }

                QGCLabel {
                    text: qsTr("QGC functions do not support shift actions")
                    width: ScreenTools.defaultFontPixelWidth * 15
                    visible: hasFirmwareSupport && !buttonActionCombo.isFwAction
                    anchors.verticalCenter: parent.verticalCenter
                }
                QGCLabel {
                    text: qsTr("No firmware support")
                    width: ScreenTools.defaultFontPixelWidth * 15
                    visible: !hasFirmwareSupport
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }*/
}
