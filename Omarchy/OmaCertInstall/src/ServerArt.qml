import QtQuick

// The server and shield use the active palette, including on a live theme swap.
Canvas {
    id: art
    property color accent: theme.accent
    property color cyan: theme.colors.cyan
    property color base: theme.background
    property color front: theme.foreground
    onAccentChanged: requestPaint()
    onCyanChanged: requestPaint()
    onBaseChanged: requestPaint()
    onFrontChanged: requestPaint()
    implicitWidth: 340
    implicitHeight: 236
    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.scale(width/340,height/236)
        c.lineJoin = "round"
        c.lineCap = "round"
        function tone(clr,a) { return Qt.rgba(clr.r,clr.g,clr.b,a) }
        function mix(a,b,t) {return Qt.rgba(a.r+(b.r-a.r)*t, a.g+(b.g-a.g)*t, a.b+(b.b-a.b)*t, 1)}
        function dot(x,y,r,color) {
            c.fillStyle=color;c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.fill()
        }
        function shape(points,fill,stroke,w) {
            c.beginPath();c.moveTo(points[0],points[1])
            for(let i=2;i<points.length;i+=2) c.lineTo(points[i],points[i+1])
            if(fill) { c.closePath();c.fillStyle=fill;c.fill() }
            if(stroke) {c.lineWidth=w;c.strokeStyle=stroke;c.stroke()}
        }
        function star(x,y,s,ink) {
            shape([x,y-s,x+s*.22,y-s*.22,x+s,y,x+s*.22,y+s*.22,x,y+s,x-s*.22,y+s*.22,x-s,y,x-s*.22,y-s*.22],ink,null,0)
        }
        function gradient(x1,y1,x2,y2,a,b) {
            const g=c.createLinearGradient(x1,y1,x2,y2)
            g.addColorStop(0,a);g.addColorStop(1,b);return g
        }
        const glow=c.createRadialGradient(165,112,16,165,112,142)
        glow.addColorStop(0,tone(accent,.15));glow.addColorStop(1,tone(accent,0))
        c.fillStyle=glow;c.fillRect(0,0,340,236)
        for(let x=8;x<340;x+=12)
            for(let y=4;y<236;y+=12) {
                const strength=1-Math.pow((x-170)/172,2)-Math.pow((y-118)/120,2)
                if(strength>0) dot(x,y,1,tone(front,.28*strength))
            }
        const wire=tone(cyan,.48)
        shape([120,145,76,169,46,152,23,165],null,wire,1.3)
        shape([147,167,104,193,104,205],null,wire,1.3)
        shape([169,60,211,36,246,55,273,40],null,wire,1.3)
        shape([234,128,271,109,303,127],null,wire,1.3)
        for(const pt of [[23,165],[104,205],[273,40],[303,127]]) {
            dot(pt[0],pt[1],6,tone(cyan,.12));dot(pt[0],pt[1],2.6,cyan)
        }
        const edge=mix(base,accent,.73)
        for(let i=2;i>=0;i--) {
            const y=39+i*35
            const x=145
            shape([x-72,y+36,x-72,y+62,x,y+98,x+72,y+62,x+72,y+36],
                  gradient(73,0,217,0,mix(base,accent,.16),mix(base,accent,.035)),edge,1.5)
            shape([x,y+72,x,y+98,x+72,y+62,x+72,y+36],mix(base,cyan,.09),edge,1.4)
            shape([x,y,x+72,y+36,x,y+72,x-72,y+36],
                  gradient(85,y,186,y+72,mix(base,accent,.33),mix(base,cyan,.12)),accent,1.6)
            shape([x-72,y+56,x,y+92,x+72,y+56],null,tone(accent,.33),1)
            for(let j=0;j<3;j++) dot(85+j*7,y+52+j*3.5,2,j===2?accent:cyan)
            shape([112,y+65,133,y+75.5],null,tone(front,.6),2.2)
        }
        shape([125,76,145,66,165,76,145,86],null,tone(accent,.72),1.3)
        shape([136,76,145,71.5,154,76,145,80.5],cyan,null,0)
        function shield(x,y,scale,fill,border,lineWidth) {
            c.save();c.translate(x,y);c.scale(scale,scale)
            c.beginPath();c.moveTo(0,-63)
            c.bezierCurveTo(13,-52,37,-45,51,-43)
            c.lineTo(51,-11);c.bezierCurveTo(51,25,29,48,0,62)
            c.bezierCurveTo(-29,48,-51,25,-51,-11)
            c.lineTo(-51,-43);c.bezierCurveTo(-37,-45,-13,-52,0,-63)
            c.closePath()
            if(fill) {c.fillStyle=fill;c.fill()}
            c.strokeStyle=border;c.lineWidth=lineWidth;c.stroke();c.restore()
        }
        shield(213,152,1.02,base,mix(base,accent,.6),2)
        shield(220,147,1,gradient(186,86,248,193,mix(base,accent,.52),mix(base,accent,.10)),accent,2.8)
        shield(220,147,.84,null,tone(front,.46),1.4)
        shape([199,146,214,161,242,129],null,cyan,7)
        star(68,49,9,accent);star(278,85,7,cyan);star(287,175,10,accent)
        star(78,200,4,cyan);star(205,16,4,accent);star(49,105,4,cyan)
    }
}
