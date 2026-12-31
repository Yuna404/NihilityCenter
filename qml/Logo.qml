import QtQuick
import QtQuick.Shapes

// The logos of the Protons, in the first color of the theme, on a 128x128 grid. "o" is how strong a part is.
Item {
    id: root
    property string name
    property color color: theme.colors.accent
    readonly property var drawings: ({
        // The black hole of NihilityOS.
        "wineland": [{ d: "M28.500 58A36 36 0 0 1 99.500 58M36.400 87.500A36 36 0 0 0 91.600 87.500", line: 11, turn: -20 },
                     { d: "M0 57C14 67 36 69 64 69S114 67 128 57C118 76 92 80 64 80S10 76 0 57Z", turn: -20 }],
        "cachyos": [{ d: "M31 13H90L75 40H45Z" }, { d: "M31 13L45 40L34 63.500H2Z", o: 0.7 }, { d: "M2 63.500H34L46 87L31 114Z", o: 0.5 }, { d: "M46 87H104L86 114H31Z", o: 0.85 },
                    { d: "M106 19A5 5 0 1 0 106 29A5 5 0 1 0 106 19Z" }, { d: "M95 44A8 8 0 1 0 95 60A8 8 0 1 0 95 44Z", o: 0.85 }, { d: "M115 65A11 11 0 1 0 115 87A11 11 0 1 0 115 65Z", o: 0.7 }],
        // The egg roll with its scarf and its two swords.
        "ge": [{ d: "M8 30C36 32 70 28 104 14C72 38 36 42 9 38Z", o: 0.75 }, { d: "M104 10L110 23L106 25L100 12Z" }, { d: "M110 14L124 8L126 13L112 19Z" },
               { d: "M18 52C22 80 36 106 62 124C32 116 14 86 12 54Z", o: 0.75 }, { d: "M5 47L25 43L26 48L6 52Z" }, { d: "M10 28L17 27L20 41L13 42Z", o: 0 },
               { d: "M64 47C68 31 85 24 99 31C113 38 116 54 107 66L104 70C94 68 74 58 64 47Z" },
               { d: "M61 52C72 64 88 73 102 75L98 84C82 82 66 73 56 61Z", o: 0.55 },
               { d: "M53 66C64 78 78 86 94 89L80 111C73 121 60 123 51 116C40 109 38 97 44 85Z" }]
    })

    Item {
        width: 128
        height: 128
        anchors.centerIn: parent
        scale: Math.min(root.width, root.height) / 128
        Repeater {
            model: root.drawings[root.name] ?? []
            Shape {
                required property var modelData
                anchors.fill: parent
                rotation: modelData.turn ?? 0
                opacity: modelData.o ?? 1
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: modelData.line ? root.color : "transparent"
                    strokeWidth: modelData.line ?? 0
                    fillColor: modelData.line ? "transparent" : root.color
                    PathSvg { path: modelData.d }
                }
            }
        }
    }
}
