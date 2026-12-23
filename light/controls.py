"""Negative controls for the conditional photon experiment."""
from copy import deepcopy
from forward import at_time,convert
from kinematics import D,check,dot,norm,precise,sub,times,number


@precise
def separation(cell):
    p,pe=convert(cell['proton'],'p')
    e,ee=convert(cell['electron'],'e')
    a,b=pe['at'],ee['at']
    distances=[]
    times_fs=[]
    for j in (0,1):
        first=max(a[0],b[0])
        u=p[j].speed()
        v=e[j].speed()
        d=sub(at_time(b,v,first),at_time(a,u,first))
        w=sub(v,u)
        h=max(D(0),-dot(d,w)/dot(w,w))
        distances.append(norm(sub(d,times(w,-h))))
        times_fs.append(first+h)
    return dict(matter_A=distances[0],antimatter_A=distances[1],time_fs=times_fs[0])


@precise
def change(spec,atom,dx,particle=None):
    result=deepcopy(spec)
    check(0<=atom<len(spec['cells']),'No such entrance channel')
    for label in (['proton','electron'] if not particle else [particle]):
        record=result['cells'][atom][label]
        at=list(record['at'])
        at[1]=number(at[1])+number(dx)
        record['at']=at
    return result


@precise
def comparisons(spec,index=2):
    original=spec['cells'][index]
    shifted=change(spec,index,'.3','electron')['cells'][index]
    tilted=deepcopy(original)
    mu=number(tilted['electron']['cosine'])
    tilted['electron']['cosine']=mu+(D('.001') if mu<0 else D('-.001'))
    return dict(aligned=separation(original),offset=separation(shifted),tilt=separation(tilted))

@precise
def move_entrance(spec,offset):
    """Start with a symmetric source. Move either the right or the left
    pair of creation events outwards, in A. Keep all other fields intact.
    """
    distance=number(offset)
    check(abs(distance)<40,'Offset must be less than 40 A')
    return change(spec,2 if distance>0 else 0,distance)
