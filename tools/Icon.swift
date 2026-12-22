// App icon for Downhill. Draw a mountain and the two edges of a carved line.
import Foundation
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

let srgb = CGColorSpace(name: CGColorSpace.sRGB)!
func ink(_ v:Int, _ a:Double = 1) -> CGColor {
    CGColor(colorSpace:srgb,components:[Double((v>>16)&255)/255,Double((v>>8)&255)/255,Double(v&255)/255,a])!
}
typealias P = CGPoint
func make(_ size: Int, _ file: URL) {
    let g = CGContext(data:nil,width:size,height:size,bitsPerComponent:8,bytesPerRow:size*4,space:srgb,bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let f = Double(size)/1024
    g.translateBy(x:0,y:Double(size))
    g.scaleBy(x:f,y:-f)
    let rect = CGRect(x:100,y:100,width:824,height:824)
    let outer = CGPath(roundedRect:rect,cornerWidth:187,cornerHeight:187,transform:nil)
    g.saveGState()
    g.setShadow(offset:CGSize(width:0,height:-8*f),blur:19*f,color:ink(0x001128,0.30))
    g.addPath(outer); g.setFillColor(ink(0x112136)); g.fillPath()
    g.restoreGState()
    g.addPath(outer); g.clip()
    func gradient(_ top:Int,_ bottom:Int,_ y0:Int,_ y1:Int) {
        let v=CGGradient(colorsSpace:srgb,colors:[ink(top),ink(bottom)] as CFArray,locations:nil)!
        g.drawLinearGradient(v,start:P(x:0,y:y0),end:P(x:0,y:y1),options:[.drawsBeforeStartLocation,.drawsAfterEndLocation])
    }
    func polygon(_ a: [Int], _ color:Int) {
        g.beginPath()
        for i in stride(from:0,to:a.count,by:2) {
            let p=P(x:a[i],y:a[i+1]); if i==0 {g.move(to:p)} else {g.addLine(to:p)}
        }
        g.closePath();g.setFillColor(ink(color));g.fillPath()
    }
    gradient(0x66B1E4,0xffeded,100,554)
    g.saveGState()
    g.addEllipse(in:CGRect(x:555,y:192,width:256,height:256));g.clip()
    gradient(0xFF913A,0xFF4019,192,400)
    g.restoreGState()
    polygon([60,420,161,381,210,424,357,322,509,429,621,363,660,412,692,398,782,464,840,384,906,410,970,337,970,678,60,678],0xa5c7df)
    polygon([56,524,209,441,294,350,336,323,406,221,492,368,524,378,594,482,665,432,706,442,757,387,944,554,944,729,30,729],0xf6fcff)
    polygon([406,221,467,311,508,369,533,378,596,480,634,457,712,592,407,624,480,556,425,488,352,543,430,406,388,438,429,334],0x3774ad)
    polygon([406,221,426,307,413,353,391,329,334,415],0xb8d9ef)
    polygon([406,221,459,321,471,364,527,469,478,431,500,504,445,421,435,331],0x163e68)
    polygon([300,354,267,438,236,468,233,490,285,457,347,399,298,493,373,454,275,565,177,592,151,523],0xb0d3ed)
    polygon([757,387,814,423,870,491,961,491,964,631,687,637,766,495,720,521,765,440],0x316998)
    g.beginPath();g.move(to:P(x:20,y:448));g.addCurve(to:P(x:588,y:540),control1:P(x:220,y:507),control2:P(x:372,y:518));g.addLine(to:P(x:795,y:536));g.addLine(to:P(x:1016,y:444));g.addLine(to:P(x:1000,y:985));g.addLine(to:P(x:20,y:985));g.closePath()
    g.saveGState();g.clip();gradient(0x418dc1,0x092243,410,840);g.restoreGState()
    g.beginPath();g.move(to:P(x:28,y:752));g.addCurve(to:P(x:970,y:439),control1:P(x:400,y:710),control2:P(x:740,y:632));g.addLine(to:P(x:958,y:988));g.addLine(to:P(x:4,y:984));g.closePath()
    g.saveGState();g.clip();gradient(0x114574,0x05162c,437,940);g.restoreGState()
    g.beginPath();g.move(to:P(x:711,y:440))
    g.addCurve(to:P(x:512,y:586),control1:P(x:597,y:481),control2:P(x:420,y:538))
    g.addCurve(to:P(x:315,y:956),control1:P(x:700,y:684),control2:P(x:841,y:692))
    g.addLine(to:P(x:62,y:933));g.addLine(to:P(x:90,y:883))
    g.addCurve(to:P(x:478,y:613),control1:P(x:477,y:758),control2:P(x:704,y:721))
    g.addCurve(to:P(x:711,y:440),control1:P(x:290,y:523),control2:P(x:575,y:470))
    g.closePath();g.setFillColor(ink(0xf6fdff));g.fillPath()
    g.move(to:P(x:145,y:948))
    g.addCurve(to:P(x:571,y:639),control1:P(x:517,y:794),control2:P(x:734,y:720))
    g.addCurve(to:P(x:263,y:954),control1:P(x:751,y:743),control2:P(x:526,y:795))
    g.closePath();g.setFillColor(ink(0x9bdbff));g.fillPath()
    for (x,y,r) in [(649,599,13),(676,642,8),(712,591,5),(700,673,6),(675,564,5),(602,588,5),(759,630,3)] {
        g.setFillColor(ink(0xf6fbff));g.fillEllipse(in:CGRect(x:x-r,y:y-r,width:r*2,height:r*2))
    }
    g.addPath(outer);g.setLineWidth(6);g.setStrokeColor(ink(0xffffff,0.23));g.strokePath()
    let d=CGImageDestinationCreateWithURL(file as CFURL,UTType.png.identifier as CFString,1,nil)!
    CGImageDestinationAddImage(d,g.makeImage()!,nil);precondition(CGImageDestinationFinalize(d))
}
let dir=URL(fileURLWithPath: CommandLine.arguments[1])
for n in [16,32,128,256,512] {
    for scale in [1,2] {
        let suffix=scale==1 ? "" : "@2x"
        make(n*scale,dir.appendingPathComponent("icon_\(n)x\(n)\(suffix).png"))
    }
}
