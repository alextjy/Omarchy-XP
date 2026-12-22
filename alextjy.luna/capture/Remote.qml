import QtQuick
import Quickshell.Services.UPower
import "."

RemoteHost {
    powerSaving: UPower.onBattery
}
