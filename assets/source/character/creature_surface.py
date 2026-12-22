"""Rasterize the game mesh UVs to shade in rest space without rays across thin surfaces."""
from pathlib import Path

import bpy
import numpy as np
from build_from_mold import arrays, curvature, smoothstep as smooth

SIZE = 1024


def samples(mesh):
    mesh.calc_loop_triangles()
    uv = np.empty(2*len(mesh.loops), dtype='f')
    mesh.uv_layers.active.data.foreach_get("uv", uv)
    indices = np.array([t.loops[:] for t in mesh.loop_triangles])
    tri = uv.reshape(-1, 2)[indices]*SIZE - .5
    # Vectorise over triangle bounding boxes. Use the closest triangle in a 3px gutter.
    lo = np.maximum(0, np.floor(tri.min(1)).astype(int)-3)
    dims = np.minimum(SIZE, np.ceil(tri.max(1)).astype(int)+4) - lo
    count = dims.prod(1)
    ids = np.repeat(np.arange(len(tri)), count)
    i = np.arange(len(ids)) - (count.cumsum()-count)[ids]
    x = lo[ids,0] + i%dims[ids,0]
    y = lo[ids,1] + i//dims[ids,0]
    a, b, c = tri.transpose(1,0,2)
    u,v = (b-a).T
    w,z = (c-a).T
    det = u*z-w*v
    det[abs(det)<1e-8] = 1e-8
    dx,dy = x-a[ids,0],y-a[ids,1]
    s = (dx*z[ids]-dy*w[ids])/det[ids]
    t = (dy*u[ids]-dx*v[ids])/det[ids]
    weights = np.column_stack((1-s-t,s,t))
    outside = np.minimum(weights,0)
    # Distance to the barycentrically clamped point.
    bary = weights-outside
    bary /= bary.sum(1,keepdims=True)
    dist = np.hypot((s-bary[:,1])*u[ids]+(t-bary[:,2])*w[ids],
                    (s-bary[:,1])*v[ids]+(t-bary[:,2])*z[ids])
    best = np.full(SIZE*SIZE,np.inf)
    np.minimum.at(best, y*SIZE+x, dist)
    take = (dist < 3.5) & (dist == best[y*SIZE+x])
    vertices = np.array([t.vertices[:] for t in mesh.loop_triangles])
    return (y[take],x[take]), vertices[ids[take]], bary[take]


def field(p, freq):
    x,y,z = (p*freq).T
    return (np.sin(x*1.72+y+.65*np.sin(3*z))*np.cos(y*1.4-z) +
            np.cos(z*1.67+x)*np.sin(y*.92-x*.66+z))*.5


def fissures(p, scale):
    # Warped 3-D cellular boundaries break into veins where the skin is stretched.
    q = p*scale
    q += .11*np.sin(q[:,[2,0,1]]*5 + np.sin(q*15)*.6) + .022*np.cos(q*29)
    cell = np.floor(q)
    nearest = np.full(len(p),1e4)
    second = nearest.copy()
    for off in np.ndindex(3,3,3):
        h = cell+off-1
        rand = np.sin(h @ np.array([[13,77,5],[81,6,57],[9,27,42.1]],dtype=float))*4171
        d = h+.15+.7*(rand-np.floor(rand))-q
        r = (d*d).sum(1)
        second = np.minimum(second,np.maximum(r,nearest))
        nearest = np.minimum(nearest,r)
    return np.sqrt(second)-np.sqrt(nearest)


def sheet(name, col, row):
    """Sample the supplied colour study for surface detail on matching anatomical regions."""
    src = bpy.data.images.load(str(Path(__file__).resolve().parents[3] /
                                   "references" / (name+".jpeg")))
    w,h = src.size
    pixels = np.empty(w*h*4, dtype='f')
    src.pixels.foreach_get(pixels)
    bpy.data.images.remove(src)
    return pixels.reshape(h,w,4)[h-1-np.clip(row.astype(int),0,h-1),np.clip(col.astype(int),0,w-1),:3]


class Paint:
    def __init__(self, p, cavity, ridge, tags, names):
        self.p = p
        self.cavity, self.ridge = cavity, ridge
        self.tags, self.names = tags, names
        self.rgb = np.zeros_like(p)
        self.emission = np.zeros_like(p)
        self.rough = np.full(len(p),.65)
        self.metal = np.zeros(len(p))
        self.grain = field(p,280)*.6 + field(p,610)*.4
        self.relief = self.grain*.07

    def layer(self, amount, rgb):
        self.rgb += amount[:,None]*(np.asarray(rgb)-self.rgb)

    def part(self, tag, rgb, rough, emit=(0,0,0), metal=0):
        mask = self.tags == self.names[tag]
        self.rgb[mask] = rgb
        self.rough[mask] = rough
        self.emission[mask] = emit
        self.metal[mask] = metal
        self.relief[mask] *= .12


def fill_gaps(pixels, known):
    """Grows the painted islands over the empty texels between them. Left white, mipmaps would drag the
    gaps into the skin and every seam would glow."""
    known = known.copy()
    while not known.all():
        total = np.zeros_like(pixels)
        count = np.zeros(known.shape, dtype='f')
        for step, axis in ((1,0),(-1,0),(1,1),(-1,1)):
            near = np.roll(known, step, axis)
            total += np.roll(pixels, step, axis) * near[...,None]
            count += near
        grow = ~known & (count > 0)
        pixels[grow] = total[grow] / count[grow][:,None]
        known |= grow


def paint(folder, obj, surface):
    me = obj.data
    coords, normals, edges = arrays(me)
    cavity, ridge = curvature(coords, normals, edges)
    tags = np.array([v.groups[0].group if v.groups else -1 for v in me.vertices])
    pos, tri, weights = samples(me)
    def interp(data):
        return np.einsum('ij,ij...->i...', weights, data[tri])
    a = Paint(interp(coords), interp(cavity), interp(ridge), tags[tri[:,0]],
              {g.name:g.index for g in obj.vertex_groups})
    surface.shade(a)
    a.rgb *= (1+.075*a.grain+.095*a.ridge)[:,None]
    heights = np.zeros((SIZE,SIZE))
    heights[pos] = a.relief
    dv,du = np.gradient(heights)
    normal = np.column_stack((-du[pos],-dv[pos],np.ones(len(a.p))))
    normal /= np.linalg.norm(normal,axis=1)[:,None]
    orm = np.column_stack((1-.36*a.cavity,a.rough,a.metal))
    textures = {}
    for key, data in [('albedo',a.rgb),('emissive',a.emission),('orm',orm),('normal',normal*.5+.5)]:
        path = folder / (obj.name+'_'+key+'.png')
        img = bpy.data.images.new(path.stem, SIZE, SIZE, alpha=False)
        # Albedo and emission palettes are specified in sRGB bytes.
        img.colorspace_settings.name = 'Non-Color'
        pixels = np.ones((SIZE,SIZE,4),dtype='f')
        pixels[pos[0],pos[1],:3] = np.clip(data,0,1)
        known = np.zeros((SIZE,SIZE), dtype=bool)
        known[pos] = True
        fill_gaps(pixels, known)
        img.pixels.foreach_set(pixels.ravel())
        img.filepath_raw = str(path)
        img.file_format = 'PNG'
        img.save()
        bpy.data.images.remove(img)
        textures[key] = path
    return textures
