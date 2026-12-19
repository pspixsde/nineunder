"""Charred hide over muscle, weathered skull and a restrained red emission."""
import numpy as np
from creature_surface import smooth, field, fissures, sheet


def shade(a):
    x,y,z = a.p.T
    f = field(a.p,18)
    grain = field(a.p,75)
    a.rgb[:] = (.182,.157,.157)
    a.rgb *= (1+.28*f+.17*grain+.39*a.ridge-.56*a.cavity)[:,None]
    a.rough = .68 + .09*grain + .07*f
    # In the side study, register the shoulder, ribs and hindquarter independently.
    col = np.interp(y,[-1.08,-.785,-.62,-.25,.25,.66,.85,1.35],
                    [694,840,949,1160,1450,1660,1780,2000])
    row = 1302 - z*704
    pigment = sheet('hellhound',col,row)
    mask = smooth(.075,.163,abs(x))*smooth(-.63,-.43,y)*smooth(.28,.65,z)
    a.rgb *= 1 + mask[:,None]*np.clip((pigment-.245)*2.65,-.69,.67)
    a.relief += mask*(pigment.mean(1)-.2)*.78
    chest = sheet('hellhound',410+x*725,1300-z*706)
    front = smooth(.18,.37,-y)*(1-smooth(.94,1.15,z))
    a.rgb *= 1 + front[:,None]*np.clip((chest-.23)*3,-.67,.66)
    a.relief += front*(chest.mean(1)-.2)*.74
    # The long breaks in the hide taper into hairline cracks.
    cut = fissures(a.p,5.1)
    heat = smooth(.02,.53,field(a.p,9)+grain*.19)*smooth(.14,.46,z)*smooth(-.8,-.52,y)
    depth = .022+.067*heat + .02*grain
    wound = (1-smooth(.007,np.maximum(.015,depth),cut))*heat
    a.layer((1-smooth(.02,depth+.065,cut))*heat,(.041,.012,.007))
    a.layer(wound,(.46,.118,.074))
    a.emission = wound[:,None]*np.array([.42,.054,.021])
    a.relief -= 1.15*wound
    # Dark bony temples around a pale eroded muzzle. Fade to charcoal above the brow.
    skull = smooth(.669,.856,-y+f*.061+.023*grain)*smooth(.85,1,z)
    skull *= 1-.64*smooth(1.171,1.26,z)
    pit = np.exp(-((abs(x)-.096)/.054)**2-((y+.799)/.069)**2-((z-1.153)/.051)**2)
    a.relief += skull*grain*.17
    a.layer(skull, np.array([.78,.681,.553])*(1+.12*grain+.11*f-.47*a.cavity)[:,None])
    a.layer(np.minimum(1,pit*1.6),(.058,.024,.021))
    nose = smooth(1.003,1.087,-y)
    a.layer(nose*.48,(.24,.148,.111))
    a.layer((1-smooth(.012,.036,cut))*skull*.55,(.19,.079,.04))
    a.layer(smooth(.62,.85,-y)*smooth(.08,.14,abs(x))*.66,(.23,.155,.132))
    # Weathering at the sockets and along the nasal crest.
    plane = smooth(.03,.085,abs(x))*smooth(.55,.78,-y)*smooth(.97,1.1,z)
    profile = sheet('hellhound',col, 1300 - z*774)
    a.rgb *= 1+plane[:,None]*np.clip((profile-.37)*1.93,-.62,.28)
    a.relief += plane*(profile.mean(1)-.34)*.78
    a.part('jaw',(.285,.205,.168),.57)
    a.part('ear',(.236,.104,.083),.64)
    a.part('temple',(.132,.043,.027),.61)
    a.part('throat',(.067,.017,.024),.52)
    a.part('jaw_tongue',(.244,.063,.071),.41)
    a.part('nostril',(.05,.022,.018),.7)
    a.part('sockets',(.075,.032,.024),.62)
    a.part('eyes',(.43,.025,.01),.23,(.65,.083,.012))
    for tag in ('teeth','jaw_teeth'):
        a.part(tag,(.685,.572,.406),.38)
    jaw = a.tags == a.names['jaw']
    a.rgb[jaw] *= (1+.3*grain[jaw]+.28*f[jaw])[:,None]
    ear = a.tags == a.names['ear']
    a.rgb[ear] *= (.81+.41*grain[ear]+.3*f[ear])[:,None]
    a.part('claws',(.106,.09,.078),.34,metal=.72)
