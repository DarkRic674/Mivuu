"""Grafiken fuer Musik-Player und Notuu. Weisse Symbole werden im Launcher eingefaerbt, deshalb gibt es nur eine Fassung fuer hell und dunkel."""
import math, os, sys
sys.argv = [sys.argv[0]]
import numpy as np, cairo
from PIL import Image, ImageFilter
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "extra"); S = 4
os.makedirs(OUT, exist_ok=True); names = []
def layer(w, h, draw):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, w*S, h*S); c = cairo.Context(s); c.scale(S, S); c.set_line_cap(cairo.LINE_CAP_ROUND); c.set_line_join(cairo.LINE_JOIN_ROUND); c.set_source_rgb(1,1,1); draw(c); s.flush()
    a = np.ndarray((h*S, w*S, 4), np.uint8, s.get_data()).copy()
    return Image.fromarray(a[..., [2,1,0,3]], "RGBa").resize((w, h), Image.BOX).convert("RGBA")
def save(im, n): im.save(f"{OUT}/{n}.png"); names.append(n)
def rr(c, x, y, w, h, r):
    c.new_sub_path()
    for cx, cy, a in ((x+w-r,y+r,-90),(x+w-r,y+h-r,0),(x+r,y+h-r,90),(x+r,y+r,180)): c.arc(cx,cy,r,math.radians(a),math.radians(a+90))
    c.close_path()
def alpha(a, col=(255,255,255)):
    o = np.zeros(a.shape+(4,), np.uint8); o[...,:3] = col; o[...,3] = np.clip(a*255, 0, 255); return Image.fromarray(o, "RGBA")
def polar(n):
    y, x = np.mgrid[0:n,0:n].astype(np.float32) - (n-1)/2; return np.hypot(x, y), np.arctan2(y, x)
# Schallplatte: Rillen mit wechselnder Helligkeit, die Mitte bekommt spaeter das Cover
n = 152; r, t = polar(n*S); r /= S
v = 26 + 9*np.sin(r*3.6) + 6*np.sin(r*1.3+1) + 4*np.sin(r*.37)
for q in (34, 47.5, 60): v -= 16*np.exp(-((r-q)/.7)**2)
v += 26*np.exp(-((r-73.6)/.8)**2) + 14*np.exp(-((r-30.5)/.7)**2)
im = np.zeros((n*S,n*S,4), np.float32); im[...,0] = v; im[...,1] = v; im[...,2] = v*1.16+3; im[...,3] = np.clip((74.5-r)*S+.5, 0, 1)*255
save(Image.fromarray(np.clip(im,0,255).astype(np.uint8),"RGBA").resize((n,n),Image.BOX), "vinyl")
# Glanz: bleibt stehen, waehrend sich die Platte darunter dreht
r, t = polar(n); g = np.zeros_like(r)
for a, w, k in ((-.75,.17,.34),(-.75+math.pi,.17,.34),(-.3,.07,.14),(-.3+math.pi,.07,.14)):
    d = np.angle(np.exp(1j*(t-a))); g += k*np.exp(-(d/w)**2)
save(alpha(g*np.clip((r-31)/4,0,1)*np.clip((73.5-r)/2,0,1)), "shine")
r, t = polar(96); save(alpha(np.clip(1-r/47.5,0,1)**2*.95), "glow")
r, t = polar(160); save(alpha(np.exp(-((r-74)/2.1)**2)*.95+np.exp(-((r-74)/5)**2)*.3), "pulse")
sh = layer(168,168,lambda c:(rr(c,20,24,128,128,12),c.fill())).getchannel("A").filter(ImageFilter.GaussianBlur(7)); a = np.asarray(sh)/255*.42; save(alpha(a,(14,10,34)), "shadow")
save(layer(128,128,lambda c:(rr(c,0,0,128,128,12),c.fill())), "square")
save(layer(8,36,lambda c:(rr(c,1,1,6,34,3),c.fill())), "bar")
save(layer(8,8,lambda c:(c.arc(4,4,2.6,0,7),c.fill())), "dot")
# Tonarm, Drehpunkt bei (24,22)
def arm(c):
    c.set_source_rgba(.05,.04,.14,.28); c.set_line_width(5); c.move_to(26,25); c.line_to(26,96); c.line_to(17,118); c.stroke()
    c.set_source_rgb(.80,.80,.88); c.set_line_width(4.4); c.move_to(24,22); c.line_to(24,94); c.line_to(15,116); c.stroke()
    c.set_source_rgb(.97,.97,1); c.set_line_width(1.6); c.move_to(23.2,22); c.line_to(23.2,94); c.line_to(14.4,115); c.stroke()
    c.save(); c.translate(14,118); c.rotate(.4); c.set_source_rgb(.36,.32,.62); rr(c,-4.5,-7,9,17,2.5); c.fill(); c.restore()
    c.arc(24,22,13,0,7); c.set_source_rgb(.86,.86,.93); c.fill(); c.arc(24,22,12.3,0,7); c.set_line_width(1.2); c.set_source_rgb(1,1,1); c.stroke()
    c.arc(24,22,6,0,7); c.set_source_rgb(.56,.52,.82); c.fill(); c.set_source_rgb(.72,.72,.82); rr(c,19,2,10,8,2.5); c.fill()
save(layer(44,136,arm), "arm")
b = layer(60,60,lambda c:(c.arc(30,29,23,0,7),c.fill())); a = np.asarray(b.getchannel("A").filter(ImageFilter.GaussianBlur(3.5)))/255*.45; o = alpha(a,(40,30,90)); o.alpha_composite(b); save(b,"big"); save(alpha(a,(40,30,90)),"bigsh")
# Symbole, 20er Raster
def ic(n, f, s=20): save(layer(s, s, lambda c:(c.scale(s/20,s/20), c.set_line_width(2), f(c))), "i_"+n)
def tri(c, x, y, w, h): c.move_to(x,y-h/2); c.line_to(x+w,y); c.line_to(x,y+h/2); c.close_path(); c.set_line_width(1.6); c.fill_preserve(); c.stroke()
ic("play", lambda c: tri(c,6.6,10,8.4,11.5), 26)
ic("pause", lambda c:(rr(c,5,4,3.8,12,1.4),rr(c,11.2,4,3.8,12,1.4),c.fill()), 26)
ic("next", lambda c:(tri(c,4.5,10,8,9),rr(c,14,4.8,2.4,10.4,1),c.fill()))
ic("prev", lambda c:(c.translate(20,0),c.scale(-1,1),tri(c,4.5,10,8,9),rr(c,14,4.8,2.4,10.4,1),c.fill()))
def head(c,x,y,d): c.move_to(x-2.6*d,y-2.9); c.line_to(x,y); c.line_to(x-2.6*d,y+2.9); c.stroke()
ic("shuffle", lambda c:(c.move_to(2.5,5.5),c.curve_to(9,5.5,9.5,14.5,16.5,14.5),c.stroke(),head(c,17.4,14.5,1),c.move_to(2.5,14.5),c.curve_to(9,14.5,9.5,5.5,16.5,5.5),c.stroke(),head(c,17.4,5.5,1)))
def rep(c): c.move_to(3,10); c.line_to(3,8.5); c.curve_to(3,6,4.5,5,6.5,5); c.line_to(16,5); c.stroke(); head(c,17,5,1); c.move_to(17,10); c.line_to(17,11.5); c.curve_to(17,14,15.5,15,13.5,15); c.line_to(4,15); c.stroke(); head(c,3,15,-1)
ic("repeat", rep)
ic("one", lambda c:(rep(c),c.move_to(8.8,8.6),c.line_to(10.4,7.6),c.line_to(10.4,12.4),c.stroke()))
def pen(c): c.translate(10,10); c.rotate(math.pi/4); c.move_to(-2.6,-8); c.line_to(2.6,-8); c.line_to(2.6,4.5); c.line_to(0,8.6); c.line_to(-2.6,4.5); c.close_path(); c.set_line_width(1.2); c.fill_preserve(); c.stroke(); c.set_operator(cairo.OPERATOR_CLEAR); c.set_line_width(1.1); c.move_to(-4,-4.8); c.line_to(4,-4.8); c.stroke()
ic("pen", pen)
def erase(c): c.translate(10,10.5); c.rotate(-.7); rr(c,-7.5,-4.2,15,8.4,2); c.fill(); c.set_operator(cairo.OPERATOR_CLEAR); c.set_line_width(1.5); c.move_to(-1.8,-5); c.line_to(-1.8,5); c.stroke()
ic("erase", erase)
ic("undo", lambda c:(c.move_to(4,8),c.line_to(12,8),c.curve_to(18.5,8,18.5,16.2,12,16.2),c.line_to(8,16.2),c.stroke(),head(c,3.4,8,-1)))
ic("trash", lambda c:(rr(c,5,6.4,10,11,2),c.fill(),rr(c,3.4,3.4,13.2,2,1),c.fill(),rr(c,7.8,1.8,4.4,2,.8),c.fill()))
ic("text", lambda c:[(c.move_to(3,y),c.line_to(3+w,y),c.stroke()) for y,w in ((4.5,14),(10,14),(15.5,8))])
ic("pin", lambda c:(rr(c,2.6,2.6,6.4,6.4,2),rr(c,11,2.6,6.4,6.4,2),rr(c,2.6,11,6.4,6.4,2),c.fill(),c.move_to(14.2,11.6),c.line_to(14.2,16.8),c.stroke(),c.move_to(11.6,14.2),c.line_to(16.8,14.2),c.stroke()))
ic("note", lambda c:(c.move_to(7.4,14.8),c.line_to(7.4,4.6),c.line_to(15.4,3),c.line_to(15.4,13),c.stroke(),c.arc(5.4,14.8,2.6,0,7),c.fill(),c.arc(13.4,13,2.6,0,7),c.fill()))
open(f"{OUT}/extra.t3s","w").write("--atlas -f rgba8888 -z auto --border transparent\n"+"".join(n+".png\n" for n in names))
# Cover fuer die eingebaute Musik
def cover(c):
    g = cairo.LinearGradient(0,0,128,128)
    for o, col in ((0,(.45,.42,1)),(.5,(.78,.46,1)),(1,(1,.56,.76))): g.add_color_stop_rgb(o,*col)
    c.set_source(g); c.paint()
    for q, al in ((74,.10),(52,.12),(30,.14)): c.arc(64,64,q,0,7); c.set_source_rgba(1,1,1,al); c.fill()
    c.set_source_rgb(1,1,1)
    for x,y in ((39,39),(66,39),(39,66)): rr(c,x,y,23,23,7); c.fill()
    c.set_line_width(4.5); c.move_to(74,85); c.line_to(74,69.5); c.line_to(87,67); c.line_to(87,82); c.stroke()
    c.arc(70.5,85,4.6,0,7); c.fill(); c.arc(83.5,82,4.6,0,7); c.fill()
layer(128,128,cover).convert("RGB").save(os.path.join(OUT,"../../romfs/album.png"))
