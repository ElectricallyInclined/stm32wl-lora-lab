"""Read the range monitor's append-only CSV without opening the serial port."""
import csv, math, sys, time
from RadioPanel import Panel
from datetime import datetime
from pathlib import Path
import tkinter as tk
from tkinter import ttk, filedialog

BG='#101d2c'
FG='#f0f5fa'
MUTED='#aec1d2'
GRID='#304458'
COLORS=('#54d9dc','#ffb45e')
RED='#ff797d'
FONT='Segoe UI'
def number(s):
    return int(s) if s and s.lstrip('-+').isdigit() else None
def sample(row):
    ok=row['status']=='OK'
    def link(tx,rx):
        return (number(row.get(tx+'_tx_dbm')),number(row.get(rx+'_rssi_dbm')) if ok else None,
                number(row.get(rx+'_snr_db')) if ok else None)
    links=[link('local','peer'),link('peer','local')]
    # Older local logs identified Board 2 by its original USB port.
    board=row.get('usb_board','2' if row.get('port','').upper()=='COM4' else '1')
    if board not in ('1','2'): return (datetime.fromisoformat(row['time'][:26]).timestamp(),[(None,None,None)]*2,ok,row['success_percent'],row['timeouts'],row['probe'],row)
    if board=='2': links.reverse()
    return (datetime.fromisoformat(row['time'][:26]).timestamp(),links,ok,row['success_percent'],row['timeouts'],row['probe'],row)
def fmt(v):
    return str(v) if v is not None else '—'
def clock(t):
    return time.strftime('%H:%M:%S',time.localtime(t))

class Graph:
    def __init__(self,root,path):
        self.root=root
        root.title('LoRa range monitor | Live radio controls | '+Path(path).name.split('-')[0])
        root.geometry('%dx%d'%(min(1480,root.winfo_screenwidth()-60),min(940,root.winfo_screenheight()-100)))
        root.minsize(1190,650)
        root.configure(bg=BG)
        self.live=Path(path)
        self.panel=Panel(root,self.live)
        main=tk.Frame(root,bg=BG)
        main.pack(side='left',fill='both',expand=True)
        bar=tk.Frame(main,bg=BG,padx=22,pady=12)
        bar.pack(fill='x')
        tk.Label(bar,text='LoRa range monitor',font=(FONT,18,'bold'),bg=BG,fg=FG).pack(side='left')
        for label,fn in [('Live log',lambda:self.load(self.live)),('Open CSV…',self.choose)]:
            ttk.Button(bar,text=label,command=fn).pack(side='right',padx=3)
        def toggle():
            if self.panel.frame.winfo_manager():self.panel.frame.pack_forget()
            else:self.panel.frame.pack(side='right',fill='y',before=main)
        ttk.Button(bar,text='Controls',command=toggle).pack(side='right',padx=3)
        self.pause=ttk.Button(bar,text='Freeze',command=self.freeze)
        self.pause.pack(side='right',padx=3)
        self.span=tk.StringVar(value='2 minutes')
        box=ttk.Combobox(bar,width=12,state='readonly',textvariable=self.span,
                         values=['30 seconds','2 minutes','5 minutes','15 minutes','Full log'])
        box.pack(side='right',padx=6)
        box.bind('<<ComboboxSelected>>',lambda e:self.draw())
        self.c=tk.Canvas(main,bg=BG,highlightthickness=0)
        self.c.pack(fill='both',expand=True)
        self.load(self.live)
        self.c.bind('<Configure>',lambda e:self.draw())
        self.c.bind('<Motion>',self.move)
        self.c.bind('<Leave>',lambda e:self.move(None))
        self.tick()
    def choose(self):
        f=filedialog.askopenfilename(initialdir=str(self.live.parent),filetypes=[('Range logs','*.csv')])
        if f:self.load(Path(f))
    def load(self,path):
        self.path=path
        self.pos=0
        self.header=None
        self.rows=[]
        self.error=''
        self.pointer=None
        self.hold=None
        self.pause.configure(text='Freeze')
        self.span.set('2 minutes' if path==self.live else 'Full log')
        self.read()
        self.draw()
    def freeze(self):
        self.hold=len(self.rows) if self.hold is None else None
        self.pause.configure(text='Resume' if self.hold is not None else 'Freeze')
        self.draw()
    def read(self):
        try:
            with self.path.open('rb') as f:
                f.seek(self.pos)
                for raw in f:
                    if not raw.endswith(b'\n'):break
                    self.pos+=len(raw)
                    fields=next(csv.reader([raw.decode('utf-8-sig').strip()]))
                    if not self.header:
                        self.header=fields
                        continue
                    self.rows.append(sample(dict(zip(self.header,fields))))
            self.error=''
        except (OSError,ValueError,KeyError,UnicodeError,csv.Error) as e:
            self.error='Cannot read this range log. '+str(e)
    def tick(self):
        self.read()
        self.draw()
        self.root.after(600,self.tick)
    def move(self,e):
        self.pointer=e.x if e else None
        self.draw()
    def draw(self):
        c=self.c
        c.delete('all')
        W=max(790,c.winfo_width());H=max(510,c.winfo_height())
        L,R=79,W-36
        def txt(x,y,s,color=FG,size=10,bold=False,anchor='w'):
            c.create_text(x,y,text=s,fill=color,font=(FONT,size,'bold' if bold else 'normal'),anchor=anchor)
        def line(x,y,u,v,color=GRID,width=1,**kw):
            c.create_line(x,y,u,v,fill=color,width=width,**kw)
        rows=self.rows[:self.hold]
        mode='Saved log' if self.path!=self.live else 'Live'
        if self.hold is not None:mode='Frozen'
        elif not rows:mode='Waiting'
        elif self.path==self.live and time.time()-rows[-1][0]>max(4,2.5*float(rows[-1][6].get('actual_interval_ms') or 1000)/1000):mode='Last sample'
        txt(25,12,mode+'   /   '+self.path.name,MUTED)
        if rows:txt(R,12,clock(rows[-1][0])+'     '+rows[-1][3]+'% returned     '+rows[-1][4]+' missed',FG,10,True,'e')
        end=rows[-1][0] if rows else time.time()
        span={'30 seconds':30,'2 minutes':120,'5 minutes':300,'15 minutes':900}.get(self.span.get(),max(10,end-rows[0][0]) if rows else 120)
        start=end-span
        visible=[r for r in rows if r[0]>=start]
        x=lambda t:L+(t-start)*(R-L)/span
        hover=self.pointer is not None and L<=self.pointer<=R and visible
        pick=min(visible,key=lambda r:abs(x(r[0])-self.pointer)) if hover else (rows[-1] if rows else None)
        for k,color in enumerate(COLORS):
            left=26+k*(W//2)
            line(left,49,left+30,49,color,3,**({'dash':(6,3)} if k else {}))
            txt(left+42,48,'Board %d sends   →   Board %d receives'%(1+k,2-k),color,12,True)
            tx,rx,snr=pick[1][k] if pick else (None,None,None)
            txt(left,80,'TX  '+fmt(tx)+' dBm      →      RX  '+fmt(rx)+' dBm      SNR  '+fmt(snr)+' dB',FG,12)
        msg='Press SW2 on the connected board to begin. Use SW3 on either board to change its power.'
        tone=MUTED
        if rows:
            last=self.rows[-1] if self.path==self.live else rows[-1]
            msg='Hover to inspect a sample. Red marks show missed replies. SW3 changes transmit power.'
            if mode=='Last sample':msg='No recent samples. Check the monitor connection or press SW2 to start a test.'
            if not last[2]:msg='No reply on the last probe. Both signal readings are unknown.';tone=RED
            alerts=[]
            for k,(_,rx,_) in enumerate(last[1]):
                if rx is not None and rx>=-10:
                    alerts.append(('LIMIT' if rx>=0 else 'High RX')+' on Board %d (%d dBm)'%(2-k,rx))
            if alerts:msg='   /   '.join(alerts)+'. Stop and separate the boards or reduce power.';tone=RED
        txt(25,113,self.error or msg,RED if self.error else tone,10,True)
        top=168;bottom=int(H*.60);t2=bottom+57;b2=H-63
        vals=[v[1] for r in visible for v in r[1] if v[1] is not None]
        lo=10*math.floor((min(vals)-5)/10) if vals else -120
        hi=10*math.ceil((max(vals)+5)/10) if vals else 0
        lo=min(lo,hi-30)
        y=lambda v:bottom-(v-lo)*(bottom-top)/(hi-lo)
        z=lambda v:b2-6-v*(b2-t2-12)/22
        txt(25,142,'Received signal   /   dBm',FG,12,True)
        txt(R,142,'Stronger toward the top',MUTED,10,False,'e')
        txt(25,t2-27,'Transmit power setting   /   dBm',FG,12,True)
        for j in range(7):
            t=start+span*j/6
            for a,b in [(top,bottom),(t2,b2)]:line(x(t),a,x(t),b)
            txt(x(t),b2+20,clock(t),MUTED,9,False,'center')
        stride=10*max(1,math.ceil((hi-lo)/70))
        for v in range(lo,hi+1,stride):
            line(L,y(v),R,y(v));txt(L-12,y(v),str(v),MUTED,10,False,'e')
        for v in [0,10,22]:
            line(L,z(v),R,z(v));txt(L-12,z(v),str(v),MUTED,10,False,'e')
        for v,col in [(-10,'#c58b45'),(0,RED)]:
            if lo<=v<=hi:line(L,y(v),R,y(v),col,1,dash=(4,5))
        for r in visible:
            if not r[2]:line(x(r[0]),bottom-6,x(r[0]),bottom+2,RED,2)
        for k,col in enumerate(COLORS):
            for index,scale in [(1,y),(0,z)]:
                prev=None
                for r in visible:
                    v=r[1][k][index]
                    if v is None:prev=None;continue
                    xx,yy=x(r[0]),scale(v)
                    if prev and 0<r[0]-prev[0]<=max(2.5,1.75*float(r[6].get('actual_interval_ms') or 1000)/1000) and r[5]!='1':
                        _,px,py=prev
                        style={'dash':(5,3)} if k else {}
                        line(px,py,xx,yy if index else py,col,2 if k else 3,**style)
                        if not index and yy!=py:line(xx,py,xx,yy,col,2,**style)
                    if span<=300 or not prev or r is pick:
                        rad=4 if r is pick else 1.6
                        c.create_oval(xx-rad,yy-rad,xx+rad,yy+rad,fill=col,outline='')
                    prev=(r[0],xx,yy)
        if hover:line(x(pick[0]),top,x(pick[0]),b2,MUTED,1,dash=(3,4))
        if not visible:txt((L+R)/2,(top+bottom)/2,'Waiting for range samples',FG,14,True,'center')
        if pick:txt(25,H-16,('Inspecting ' if hover else 'Last reading ')+clock(pick[0])+'    /    Probe '+pick[5]+('    /    No reply' if not pick[2] else ''),FG)
        txt(R,H-16,'Local time     ·     Gaps indicate missing data',MUTED,10,False,'e')

if __name__=='__main__':
    root=tk.Tk()
    Graph(root,Path(sys.argv[1]))
    root.mainloop()


