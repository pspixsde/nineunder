"""Standing quadruped. Shoulder over the forepaw, heel raised clear of the ground."""
import math
from scoriath_body import mirror

NAME = 'hellhound'
BUDGET = 15000


def sculpt(m):
    e = m.mass
    # Deep brisket tapering into the loin; steeper upper neck than the line of the throat.
    e.ell((0,-.066,.872),(.195,.372,.236),(-8,0,0))
    e.ell((0,-.274,.893),(.185,.222,.257),(-21,0,0))
    e.ell((0,.318,.924),(.135,.343,.142),(7,0,0))
    e.ell((0,.658,.926),(.165,.23,.166))
    e.ell((0,-.483,1.121),(.14,.317,.164),(-48,0,0))
    e.ell((0,-.619,1.289),(.143,.192,.148),(15,0,0))
    # Nose bridge and the maxilla form one solid overhanging the jaw.
    m.sweep('skin',[(0,-.633,1.276,.132,.113),(0,-.78,1.265,.097,.092),
                    (0,-.91,1.215,.069,.069),(0,-1.048,1.159,.066,.059),
                    (0,-1.081,1.143,.053,.041)],16)
    m.ell((0,-.766,1.321),(.072,.124,.058),(25,0,0))
    m.muscle((0,-.669,1.179),(0,-.791,1.141),.071,.054)
    # Pairs of dorsal processes continue down the tail.
    for i, z in enumerate([1.37,1.32,1.27,1.215,1.18,1.157,1.14,1.13,1.111,1.097,
                           1.09,1.076,1.069,1.067,1.067,1.063,1.063,1.066,1.072,1.078,1.085]):
        y = -.459 + i*.056
        m.ell((0,y,z-.007),(.029,.05,.035),(-29,0,0))
        m.sweep('skin',[(0,y-.027,z-.056,.032),(0,y+.021,z+.017,.021),
                        (0,y+.044,z+.031+.009*math.sin(5*i),.003)])
    tail = [(0,.725,.972,.068),(0,.863,.934,.052),(0,.966,.79,.037),
            (.036,1.003,.615,.027),(.067,1.064,.49,.022),(.109,1.163,.382,.017),
            (.17,1.285,.332,.012),(.195,1.348,.32,.003)]
    m.sweep('skin',tail,12)
    for a,b in zip(tail,tail[1:]):
        for t in (0,.5):
            x,y,z,r = [i+(j-i)*t for i,j in zip(a,b)]
            m.ell((x,y+r*.72,z+r*.36),(r*.62,r*.5,r*.88),(-25,0,0))
    for side in (-1,1):
        def p(x,y,z):
            return mirror((x,y,z),side)
        # Serratus, exposed ribs, stretched skin over scapula and neck.
        for i in range(7):
            y = -.17+i*.061
            d = .195-.0017*i*i
            m.sweep('skin',[(*p(.069,y+.035,1.05),.022),
                            (*p(d*.81,y+.051,1.006),.023),
                            (*p(d+.021,y+.05,.895),.023),
                            (*p(d+.006,y+.009,.784+.008*i),.024),
                            (*p(d*.69,y-.058,.702+.013*i),.018),
                            (*p(.05,y-.12,.678+.015*i),.011)],9)
        m.muscle(p(.05,-.35,1.112),p(.166,-.25,.84),.064,.078)
        m.muscle(p(.101,-.582,1.33),p(.15,-.352,.912),.047,.062)
        m.muscle(p(.103,-.646,1.178),p(.082,-.418,.797),.035,.051)
        # Forearm folds toward the rear at the elbow.
        shoulder,elbow,carpal = p(.156,-.318,.865),p(.174,-.17,.588),p(.172,-.228,.182)
        e.ell(p(.147,-.228,.924),(.096,.12,.22),(21,side*7,0))
        e.chain(shoulder,elbow,.091,.053)
        e.chain(elbow,carpal,.058,.032)
        m.ell(p(.186,-.197,.511),(.048,.06,.114),(-6,0,0))
        m.muscle(p(.204,-.226,.587),p(.186,-.25,.203),.022,.013)
        m.ell(carpal,(.047,.052,.059))
        m.muscle(carpal,p(.175,-.277,.081),.042,.059)
        # Rear thigh sweeps forward to stifle, then back to the high, angled hock.
        hip,knee,hock = p(.132,.66,.934),p(.143,.553,.581),p(.16,.872,.35)
        e.ell(p(.128,.656,.81),(.112,.147,.219),(18,side*2,0))
        e.chain(hip,knee,.108,.068)
        e.chain(knee,hock,.066,.042)
        e.ell(p(.148,.682,.542),(.071,.148,.073),(-34,0,0))
        m.muscle(p(.153,.73,.756),p(.152,.675,.53),.054,.05)
        m.muscle(p(.168,.661,.574),p(.165,.896,.36),.032,.024)
        m.ell(hock,(.047,.055,.061))
        m.muscle(hock,p(.165,.839,.093),.039,.044)
        for x,y in ((.176,-.275),(.165,.812)):
            m.ell(p(x,y,.069),(.078,.087,.067))
            m.ell(p(x,y-.048,.051),(.084,.092,.043))
            for i in range(4):
                u = x+(i-1.5)*.043
                v = y-.114+.016*abs(i-1.5)
                m.ell(p(u,v,.045),(.026,.048,.036),(-12,0,0))
                m.sweep('claws',[(*p(u,v-.026,.05),.019),(*p(u,v-.052,.04),.015),
                                 (*p(u,v-.077,.008),.002)])
        m.spike('claws',p(.14,-.2,.157),p(.127,-.208,.103),.012)
        # The orbit sits above the cheek arch. Use a dark sclera around the ember.
        m.ell(p(.092,-.741,1.338),(.057,.093,.037),(17,side*-22,0))
        m.muscle(p(.124,-.692,1.26),p(.074,-.85,1.221),.041,.033)
        m.ell(p(.072,-.865,1.21),(.029,.085,.044),(24,0,0))
        m.bead('sockets',p(.089,-.793,1.295),(.046,.032,.039),(0,0,side*34),10)
        m.bead('eyes',p(.105,-.815,1.291),(.014,.014,.014),sides=9)
        m.bead('nostril',p(.019,-1.072,1.144),(.018,.012,.031),(24,side*14,0))
        m.bead('temple',p(.107,-.696,1.192),(.019,.046,.039),(22,0,0))
        # Tooth sockets follow the angled muzzle. Both rows wrap across the nose.
        m.sweep('jaw',[(*p(.105,-.62,1.23),.039),(*p(.095,-.74,1.116),.034),
                       (*p(.064,-.94,1.031),.022),(*p(.038,-1.034,1.014),.022),
                       (*p(-.007,-1.036,1.015),.018)],10)
        for i in range(10):
            t = i/9
            y = -1.032+.238*t
            x = .054+.039*t
            z = 1.114+.105*t
            length = .108 if i==1 else .033+.021*math.sin(i*8)**2
            m.sweep('teeth',[(*p(x,y,z+.011),.015),(*p(x+.002,y+.002,z-.012),.012),
                             (*p(x-.006,y+.016,z-length),.001)])
            m.spike('jaw_teeth',p(x-.009,y+.013,z-.096),p(x-.004,y+.006,z-.047-.011*(i%2)),.013)
        for i in range(3):
            x = .008+i*.016
            m.spike('teeth',p(x,-1.06,1.123),p(x,-1.063,1.064+.004*i),.011,7)
            m.spike('jaw_teeth',p(x,-1.044,1.023),p(x,-1.054,1.06+.011*(i==2)),.009,7)
        # A scalloped ear with a recessed inner plane. The right tip folds over.
        ear = [(.07,1.39),(.138,1.463),(.212,1.495),(.264,1.518),
               (.243,1.466),(.22,1.454),(.228,1.427),(.199,1.398),
               (.197,1.38),(.136,1.306),(.084,1.339)]
        path = []
        for i,(x,z) in enumerate(ear):
            y = -.624+(z-1.35)*.45
            if side<0 and i in (2,3,4):
                z -= (.01,.048,.021)[i-2]
                y -= .026
            path.append(p(x,y,z))
        centre = p(.154,-.599,1.4)
        m.muscle(p(.082,-.616,1.371), p(.125,-.573,1.375), .044,.021)
        for i,a in enumerate(path):
            m.muscle(a,path[i-1],.008,.01)
        bm = m.part('ear')
        front = bm.verts.new(centre)
        back = bm.verts.new(centre+p(0,.044,0))
        rim = [bm.verts.new(a) for a in path]
        for i,a in enumerate(rim):
            b = rim[i-1]
            if side==1:
                a,b = b,a
            bm.faces.new([front,a,b])
            bm.faces.new([back,b,a])
    m.bead('throat',(0,-.882,1.116),(.055,.175,.052),(23,0,0),12)
    m.bead('jaw_tongue',(0,-.901,1.071),(.053,.134,.025),(22,0,0),10)


def fit(obj):
    verts = obj.data.vertices
    floor = min(v.co.z for v in verts)
    shoulder = max(v.co.z for v in verts if -.30 < v.co.y < -.17)
    for v in verts:
        z = (v.co.z-floor)*1.1/(shoulder-floor)
        # Raise elbow and stifle while keeping the foot plants and shoulder fixed.
        v.co.z = z + .055*math.sin(math.pi*min(1,z/1.1))
    print("Shoulder 1.10 m, vertical factor", 1.1/(shoulder-floor), "nose to rump", max(v.co.y for v in verts if v.co.z > .88)
          - min(v.co.y for v in verts))
