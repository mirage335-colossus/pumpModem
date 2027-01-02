"""Read-only NTP client. No system or service settings are written."""
from datetime import datetime, timezone
import time, struct, socket
offset=2208988800
print('utc','provider','ipv4','stratum','leap','rtt_ms','server_minus_host_ms',sep='\t')
for host in ('time.google.com','time.cloudflare.com','pool.ntp.org'):
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.settimeout(2.)
        try:
            s.connect((host,123))
            data=bytearray(48)
            data[0]=0x23
            t1=time.time()
            struct.pack_into('!Q',data,40,int((t1+offset)*2**32))
            s.send(data)
            reply=s.recv(512)
            t4=time.time()
            if (len(reply)<48 or reply[0]&7!=4 or reply[0]>>6==3 or
                not 1<=reply[1]<=15 or reply[24:32]!=data[40:48]):
                raise ValueError('invalid or unsynchronized response')
            t2,t3=[x/2**32-offset for x in struct.unpack_from('!QQ',reply,32)]
            rtt=(t4-t1)-(t3-t2)
            delta=((t2-t1)+(t3-t4))/2
            print(datetime.fromtimestamp(t4,timezone.utc).isoformat(),host,
                  s.getpeername()[0],reply[1],reply[0]>>6,f'{1000*rtt:.3f}',f'{1000*delta:+.3f}',sep='\t')
        except (OSError,ValueError) as e:
            print('#',host,str(e))
