# Does every opening of length D contain a complete visit to every slot?
import itertools
def ok(n,d,o,D):  # rotation of n slots each d+o; opening starts anywhere
    per=n*(d+o)
    # worst case: visit k starts at k*(d+o)+m*per; need a start s with ph<=s and s+d<=ph+D
    return all(any(ph<=k*(d+o)+m*per+1e-9 and k*(d+o)+m*per+d<=ph+D+1e-9 for m in range(0,40)) for k in range(n) for ph in [i*per/400 for i in range(400)])
for D in(2,5,8,10,15,20):
    for d,o in((.25,.15),(.5,.15),(.5,.3),(1,.3)):
        n=0
        while n<60 and ok(n+1,d,o,D): n+=1
        print(f"opening {D:2d} s, tone {d} s + {o} s gap: {n:2d} slots, frame {n*(d+o):.1f} s, span at 15 kHz spacing {max(0,n*15+5)} kHz")
print("20 MHz at 15 kHz spacing, 0.65 s slots:",round(20000/15*.65),"s per rotation")
