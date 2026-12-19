// Pegasus Frontend
// Copyright (C) 2017-2018  Mátyás Mustoha
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

import "common"
import QtQuick 2.15

FocusScope {
    id: root

    signal close

    property var appEntries: Internal.settings.providers.androidApps()
    property string selectedPackage: ""

    anchors.fill: parent
    enabled: focus

    function classificationIndex(value) {
        if (value === "vr") return 2;
        if (value === "android") return 1;
        return 0;
    }

    function classificationLabel(value) {
        if (value === "vr") return qsTr("VR Game");
        if (value === "android") return qsTr("Android App");
        if (value === "auto-vr") return qsTr("Automatic (VR)");
        if (value === "auto-android") return qsTr("Automatic (Android)");
        return qsTr("Automatic");
    }

    function applyClassification(index) {
        if (!selectedPackage)
            return;
        var value = classificationChoices.get(index).value;
        Internal.settings.providers.setAndroidAppClassification(selectedPackage, value);
        appEntries = Internal.settings.providers.androidApps();
        Internal.settings.reloadProviders();
    }

    Keys.onPressed: {
        if (api.keys.isCancel(event) && !event.isAutoRepeat) {
            event.accepted = true;
            root.close();
        }
    }

    ScreenHeader {
        id: header
        text: qsTr("Classify Quest apps") + api.tr
    }

    Text {
        id: explanation
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: vpx(24)
        text: qsTr("Automatic uses Oculus' VR activity registration. Override an app if it appears in the wrong collection.") + api.tr
        color: "#ccc"
        font.family: globalFonts.sans
        font.pixelSize: vpx(16)
        wrapMode: Text.WordWrap
    }

    ListView {
        id: appList
        anchors.top: explanation.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: vpx(18)
        clip: true
        model: root.appEntries
        focus: true
        highlightRangeMode: ListView.ApplyRange
        preferredHighlightBegin: height * 0.35
        preferredHighlightEnd: height * 0.65
        highlightMoveDuration: 120
        spacing: vpx(4)

        delegate: FocusScope {
            id: entry
            width: ListView.view.width
            height: vpx(76)

            Rectangle {
                anchors.fill: parent
                color: "#454545"
                radius: vpx(4)
                visible: ListView.isCurrentItem || rowMouse.containsMouse
            }

            Column {
                anchors.left: parent.left
                anchors.leftMargin: vpx(16)
                anchors.right: classification.left
                anchors.rightMargin: vpx(12)
                anchors.verticalCenter: parent.verticalCenter
                spacing: vpx(3)

                Text {
                    width: parent.width
                    text: model.name
                    color: "#fff"
                    font.family: globalFonts.sans
                    font.pixelSize: vpx(18)
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    text: model.packageName
                    color: "#aaa"
                    font.family: globalFonts.sans
                    font.pixelSize: vpx(12)
                    elide: Text.ElideRight
                }
            }

            MultivalueOption {
                id: classification
                anchors.right: parent.right
                anchors.rightMargin: vpx(12)
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width * 0.38
                fontSize: vpx(15)
                horizontalPadding: vpx(6)
                label: ""
                value: root.classificationLabel(model.classification) + api.tr
                onActivate: {
                    appList.currentIndex = index;
                    root.selectedPackage = model.packageName;
                    classificationBox.index = root.classificationIndex(
                        model.classification === "vr" || model.classification === "android"
                            ? model.classification : "auto");
                    classificationBox.focus = true;
                }
            }

            MouseArea {
                id: rowMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: classification.activate()
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: root.appEntries.length === 0
        width: parent.width * 0.8
        text: qsTr("No launchable third-party apps were found.") + api.tr
        color: "#ccc"
        font.family: globalFonts.sans
        font.pixelSize: vpx(18)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }

    ListModel {
        id: classificationChoices
        ListElement { name: QT_TR_NOOP("Automatic"); value: "auto" }
        ListElement { name: QT_TR_NOOP("Android App"); value: "android" }
        ListElement { name: QT_TR_NOOP("VR Game"); value: "vr" }
    }

    MultivalueBox {
        id: classificationBox
        z: 3
        model: classificationChoices
        index: 0
        onClose: appList.focus = true
        onSelect: root.applyClassification(index)
    }
}
