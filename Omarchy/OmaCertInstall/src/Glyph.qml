import QtQuick

Canvas {
    id: root
    property string symbol
    property color ink: theme.foreground
    implicitHeight: 20
    implicitWidth: 20
    onSymbolChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.scale(width / 24, height / 24)
        c.strokeStyle = ink
        c.lineWidth = 1.85
        c.lineCap = "round"
        c.lineJoin = "round"
        function line(...points) {
            c.beginPath()
            c.moveTo(points[0],points[1])
            for(let i=2; i<points.length; i+=2) c.lineTo(points[i],points[i+1])
            c.stroke()
        }
        function ring(x,y,r) {
            c.beginPath(); c.arc(x,y,r,0,2*Math.PI); c.stroke()
        }
        function box(x,y,w,h) {
            c.beginPath(); c.roundedRect(x,y,w,h,2,2); c.stroke()
        }
        switch(symbol) {
        case "close": line(6,6,18,18); line(18,6,6,18); break
        case "keyboard":
            box(1.5,5,21,14)
            for(let k=5; k<21; k+=3.5) { line(k,9,k+.2,9); line(k,12,k+.2,12) }
            line(8,15.2,16,15.2);break
        case "arrow": line(4,12,20,12,13,5);line(20,12,13,19);break
        case "external": line(13,4,20,4,20,11);line(20,4,10,14);line(9,5,4,5,4,20,19,20,19,15);break
        case "fetch": line(12,3,12,15,7,10);line(12,15,17,10);line(4,15,4,20,20,20,20,15);break
        case "check": line(4,12,10,18,20,6);break
        case "add": line(12,4,12,20);line(4,12,20,12);break
        case "copy": box(8,8,12,13);line(5,16,3,16,3,3,15,3,15,5);break
        case "dashboard": box(3,3,7,9);box(14,3,7,5);box(3,16,7,5);box(14,12,7,9);break
        case "bell":
            c.beginPath(); c.moveTo(4,17); c.quadraticCurveTo(6,14,6,9)
            c.bezierCurveTo(6,1,18,1,18,9); c.quadraticCurveTo(18,14,20,17)
            c.closePath(); c.stroke();line(10,20,11,21,13,21,14,20);break
        case "clock": ring(12,12,9);line(12,6,12,12,16,14);break
        case "manage": line(2,7,12,2,22,7,12,12,2,7);line(2,12,12,17,22,12);line(2,17,12,22,22,17);break
        case "refresh":
            c.beginPath(); c.arc(12,12,8,Math.PI*1.86,Math.PI*1.6);c.stroke()
            line(15,3.5,20,8.5,21,2);break
        case "trash": line(3,6,21,6);line(8,6,8,3,16,3,16,6)
            line(5,6,6,21,18,21,19,6); line(10,10,10,17);line(14,10,14,17);break
        case "globe":
            ring(12,12,9.5);line(3,12,21,12)
            c.beginPath();c.ellipse(8,2.5,8,19);c.stroke();break
        case "info": ring(12,12,9.5);line(12,11,12,16);line(12,7.5,12,7.6);break
        case "certificate":
            box(3,3,18,14); line(7,7,16,7);line(7,11,10,11);ring(16,14,3.5)
            line(13,17,13,22,16,20,19,22,19,17);break
        case "shield":
            c.beginPath(); c.moveTo(12,2); c.lineTo(20,5); c.lineTo(20,11)
            c.quadraticCurveTo(20,18,12,22); c.quadraticCurveTo(4,18,4,11)
            c.lineTo(4,5); c.closePath(); c.stroke();line(8,12,11,15,16,9);break
        }
    }
}
