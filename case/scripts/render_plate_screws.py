import trimesh,numpy as np,json,matplotlib; matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle
d="out/s145_ugreen_buttons"; info=json.load(open(f"{d}/info.json")); ps=info['plate_screws']
L=lambda n: trimesh.load(f"{d}/{n}_asm.stl")
body,car,plate,board=L("Mac_Mini_grokface"),L("Carrier_grokface_169"),L("Front_Plate_grokface_plain"),L("board_ref")
def sec(ax,m,origin,normal,proj,color,lw=1.0):
    s=m.section(normal,origin)
    if s is None: return
    for e in s.discrete: ax.plot(e[:,proj[0]],e[:,proj[1]],color=color,lw=lw)
# 1. side section through each plate screw (plane x = screw axis)
fig,axs=plt.subplots(1,2,figsize=(15,7))
for ax,s in zip(axs,ps):
    for m,c,lw in [(body,'#666',1.3),(plate,'#4466aa',1.2),(car,'#4a8a5a',1.0),(board,'#a65f3a',0.8)]: sec(ax,m,[s['x'],0,0],[1,0,0],(1,2),c,lw)
    y0=s['seat_y']; z=s['z']
    ax.add_patch(Rectangle((y0-1.6,z-1.9),1.6,3.8,fc='#222',ec='#222'))               # M2 pan head
    ax.add_patch(Rectangle((y0,z-1.0),8.0,2.0,fc='none',ec='#222',lw=1.2,hatch='////'))  # M2 x 8 shank
    ax.plot([y0+8,y0+10],[z,z],color='#222',lw=0.8,ls='--'); ax.text(y0+10.2,z+0.3,"M2 x 10 tip",fontsize=7,color='#444')
    ax.annotate("pad closes the %.2f mm leg gap"%s['gap'],(s['body_face']-0.3,z+3.0),(s['body_face']+3,z+8),fontsize=8,arrowprops=dict(arrowstyle='->',lw=.7))
    ax.set_xlim(-24,2); ax.set_ylim(-1,24); ax.set_aspect('equal'); ax.grid(alpha=.25)
    ax.set_title("Plate screw at x = %.2f. Plate blue, body grey, carrier green, screw black"%s['x'],fontsize=10)
    ax.set_xlabel("y (mm), front to back"); ax.set_ylabel("z (mm)")
plt.tight_layout(); plt.savefig(f"{d}/preview_section_plate_screws_s145_ugreen.png",dpi=110); plt.close()
# 2. depth maps: plate seen from the front (screw heads under the chin) and from the back (pads)
def depth(m,xs,zs,y0,dirn):
    X,Z=np.meshgrid(xs,zs); o=np.c_[X.ravel(),np.full(X.size,y0),Z.ravel()]
    loc,ir,_=m.ray.intersects_location(o,np.tile([0,dirn,0],(len(o),1)))
    D=np.full(len(o),np.nan)
    for l,i in zip(loc,ir):
        v=l[1]*dirn
        if np.isnan(D[i]) or v<D[i]: D[i]=v
    return X,Z,D.reshape(X.shape)
xs=np.arange(22,75,0.2); zs=np.arange(-0.5,22,0.2)
fig,axs=plt.subplots(2,1,figsize=(11,9))
for ax,(dirn,y0,title,cm) in zip(axs,[(1,-60,"Front plate from the front, lower part. Circles: the two M2 screws, driven in under the chin",'Blues_r'),
                                   (-1,40,"Front plate from the back, lower part. Circles: the 6 mm pads that sit against the body",'Blues')]):
    X,Z,D=depth(plate,xs,zs,y0,dirn); ax.pcolormesh(X,Z,D,shading='auto',cmap=cm)
    for s in ps:
        ax.add_patch(plt.Circle((s['x'],s['z']),3.0 if dirn<0 else 2.3,fill=False,color='#c07020',lw=1.6))
    ax.set_aspect('equal'); ax.set_title(title,fontsize=10); ax.set_xlabel("x (mm)" + (", left to right facing the front" if dirn>0 else ", mirrored, seen from behind")); ax.set_ylabel("z (mm)")
    if dirn<0: ax.invert_xaxis()
plt.tight_layout(); plt.savefig(f"{d}/preview_plate_screws_front_back_s145_ugreen.png",dpi=110); plt.close()
