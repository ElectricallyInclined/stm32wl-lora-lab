"""Live paired-radio settings. The serial monitor owns the port."""
import json, math, time, os
from decimal import Decimal
from pathlib import Path
import tkinter as tk
from tkinter import ttk, messagebox, simpledialog

BASE=[15000,1000,8,7,0,1,28,0,0,0,0,0]
PRESETS={'Fast':(7,2,1),'Balanced':(7,0,1),'Medium range':(9,0,1),
         'Long range':(10,0,2),'Maximum sensitivity':(12,0,4)}
POWER=[0,5,10,14,17,20,22]
LD=['Auto','Off','On']
BG='#192d40';FG='#f2f6fa';DIM='#bbccdc';ACC='#54d9dc';WARN='#ffbc72'
def timing(v):
    f,interval,pre,sf,bw,cr,n,a,b,g,m,l=v
    sym=(1<<sf)/(125<<bw)
    de=(sym>=16) if not l else l==2
    symbols=pre+4.25+8+math.ceil((8*n-4*sf+44)/(4*(sf-2*de)))*(4+cr)
    air=sym*symbols
    limit=2*math.ceil(air)+300
    return air,limit,max(interval,limit+50),de

class Panel:
    def __init__(self,parent,log):
        self.base=str(log);self.pos=0;self.active=None;self.dirty=False;self.loading=False
        self.notice='Waiting for the USB monitor';self.pending=False;self.lastsend=0
        self.saved=Path(__file__).with_name('Profiles.json')
        try:self.profiles=json.loads(self.saved.read_text())
        except (OSError,ValueError):self.profiles={}
        self.frame=tk.Frame(parent,bg=BG,width=387)
        self.frame.pack(side='right',fill='y')
        self.frame.pack_propagate(False)
        scroll=ttk.Scrollbar(self.frame)
        scroll.pack(side='right',fill='y')
        canvas=tk.Canvas(self.frame,bg=BG,highlightthickness=0,yscrollcommand=scroll.set)
        canvas.pack(fill='both',expand=True)
        scroll.config(command=canvas.yview)
        body=tk.Frame(canvas,bg=BG,padx=16,pady=9)
        win=canvas.create_window(0,0,window=body,anchor='nw')
        body.bind('<Configure>',lambda e:canvas.configure(scrollregion=canvas.bbox('all')))
        canvas.bind('<Configure>',lambda e:canvas.itemconfigure(win,width=e.width))
        def wheel(e):
            if str(e.widget).startswith(str(self.frame)) and body.winfo_height()>canvas.winfo_height():
                canvas.yview_scroll(-int(e.delta/120),'units')
        parent.bind_all('<MouseWheel>',wheel,add='+')
        def row():
            f=tk.Frame(body,bg=BG);f.pack(fill='x',pady=2);return f
        def label(text,color=FG,size=10,bold=False):
            t=tk.Label(body,text=text,bg=BG,fg=color,font=('Segoe UI',size,'bold' if bold else 'normal'),wraplength=331,justify='left',anchor='w')
            t.pack(fill='x',pady=2);return t
        def btn(f,name,fn):
            b=ttk.Button(f,text=name,command=fn);b.pack(side='left',expand=True,fill='x',padx=2);return b
        label('Radio controls   /   '+Path(log).name.split('-')[0],FG,15,True)
        self.live=label('',ACC)
        self.note=label('',WARN)
        f=row()
        btn(f,'Start test',lambda:self.send('START'));btn(f,'Stop test',lambda:self.send('STOP'));btn(f,'Read pair',self.query)
        ttk.Separator(body).pack(fill='x',pady=7)
        label('Shared settings',FG,12,True)
        f=row()
        self.preset=ttk.Combobox(f,state='readonly',values=list(PRESETS)+list(self.profiles),width=20)
        self.preset.pack(side='left',fill='x',expand=True)
        self.preset.set('Choose profile')
        self.preset.bind('<<ComboboxSelected>>',self.select)
        btn(f,'Save as…',self.save)
        self.fields={}
        def field(key,title,values=None):
            f=row();tk.Label(f,text=title,bg=BG,fg=DIM,font=('Segoe UI',10)).pack(side='left')
            var=tk.StringVar();self.fields[key]=var
            if values is None:b=ttk.Entry(f,width=15,textvariable=var)
            else:b=ttk.Combobox(f,width=13,textvariable=var,state='readonly',values=values)
            b.pack(side='right')
            var.trace_add('write',self.changed)
        field('freq','Frequency (MHz)')
        field('sf','Spreading factor',list(range(7,13)))
        field('bw','Bandwidth (kHz)',[125,250,500])
        field('cr','Coding rate',['4/5','4/6','4/7','4/8'])
        field('ld','Low data rate optimization',LD)
        field('pre','Preamble (8–64 symbols)')
        field('size','Probe and reply (20–255 bytes)')
        field('interval','Requested interval (250–60000 ms)')
        self.estimate=label('',ACC)
        f=row()
        for j,t in enumerate(['','Board 1','Board 2']):
            tk.Label(f,text=t,bg=BG,fg=[FG,ACC,WARN][j],font=('Segoe UI',10,'bold')).grid(row=0,column=j,sticky='ew')
        for i,(key,t,values) in enumerate([('p','TX (dBm)',POWER),('g','RX gain',['Normal','Boosted']),('m','Test TX',['Enabled','Muted'])],1):
            tk.Label(f,text=t,bg=BG,fg=DIM,font=('Segoe UI',10)).grid(row=i,column=0,sticky='w')
            for j in range(2):
                v=tk.StringVar();self.fields[key+str(j)]=v
                ttk.Combobox(f,state='readonly',width=10,values=values,textvariable=v).grid(row=i,column=j+1,padx=3,pady=2,sticky='ew')
                v.trace_add('write',self.changed)
        for j in range(3):f.columnconfigure(j,weight=1)
        label('Mute blocks test and LED transmissions. Both radios still exchange configuration packets.',DIM,9)
        self.action=tk.Button(body,text='Apply to both boards',bg=ACC,fg='#092432',activebackground='#99eeef',relief='flat',font=('Segoe UI',11,'bold'),pady=6,command=self.apply)
        self.action.pack(fill='x',pady=5)
        f=row();btn(f,'Use current values',self.restore);btn(f,'Recovery…',self.recover)
        label('Settings reset to Balanced on power-up. Keep the console open. Use permitted frequencies and power.',DIM,9)
        self.fill(BASE)
        self.dirty=False
        self.poll()
    def values(self):
        x={k:v.get() for k,v in self.fields.items()}
        f=Decimal(x['freq'])*1000-900000
        if not f.is_finite() or f!=int(f) or not 2500<=f<=27500:raise ValueError('Use 902.500–927.500 MHz in 1 kHz steps.')
        v=[int(f),int(x['interval']),int(x['pre']),int(x['sf']),[125,250,500].index(int(x['bw'])),int(x['cr'][-1])-4,int(x['size']),int(x['p0']),int(x['p1'])]
        for key,on in [('g','Boosted'),('m','Muted')]:v.append(sum((1<<j) for j in range(2) if x[key+str(j)]==on))
        v.append(LD.index(x['ld']))
        if not (250<=v[1]<=60000 and 8<=v[2]<=64 and 20<=v[6]<=255):raise ValueError('Check the interval, preamble and packet size ranges.')
        return v
    def fill(self,v):
        self.loading=True
        for key,val in zip(['freq','interval','pre','sf','bw','cr','size','p0','p1','ld'],
            ['%.3f'%(900+v[0]/1000),v[1],v[2],v[3],125<<v[4],'4/'+str(v[5]+4),v[6],v[7],v[8],LD[v[11]]]):
            self.fields[key].set(val)
        for j in range(2):
            self.fields['g'+str(j)].set('Boosted' if v[9]&(1<<j) else 'Normal')
            self.fields['m'+str(j)].set('Muted' if v[10]&(1<<j) else 'Enabled')
        self.loading=False;self.changed()
    def changed(self,*_):
        if self.loading:return
        self.dirty=True
        try:
            v=self.values();a,t,p,de=timing(v)
            self.estimate.config(text='%.1f ms per packet   ·   %d ms timeout\n%d ms effective interval   ·   Optimization %s'%(a,t,p,'on' if de else 'off'),fg=ACC)
        except Exception as e:self.estimate.config(text=str(e),fg=WARN)
    def select(self,*_):
        name=self.preset.get()
        if name in self.profiles:self.fill(self.profiles[name]);return
        v=BASE.copy();v[3:6]=PRESETS[name]
        self.fill(v)
    def save(self):
        try:v=self.values()
        except Exception as e:return messagebox.showerror('Settings',str(e))
        name=simpledialog.askstring('Save profile','Name for these settings')
        if not name:return
        if name in PRESETS:return messagebox.showerror('Profile','Choose a different name from the built-in profiles.')
        if name in self.profiles and not messagebox.askyesno('Profile','Replace this saved profile?'):return
        self.profiles[name]=v
        self.saved.write_text(json.dumps(self.profiles,indent=2))
        self.preset.configure(values=list(PRESETS)+list(self.profiles));self.preset.set(name)
    def restore(self):
        if self.active:self.fill(self.active);self.dirty=False;self.preset.set('Current settings')
    def connected(self):
        try:return time.time()-os.path.getmtime(self.base+'.alive')<4
        except OSError:return False
    def send(self,cmd):
        if not self.connected():return messagebox.showerror('Monitor offline','Open the range monitor with the USB board connected.')
        p=Path(self.base+'.cmd')
        if p.exists():return messagebox.showinfo('Please wait','The previous command is still queued.')
        q=p.with_suffix('.tmp');q.write_text(cmd,encoding='ascii');q.replace(p)
        self.notice='Sent '+cmd.split(',')[0]+'. Waiting for the board…'
        self.lastsend=time.time()
    def query(self):
        self.dirty=False;self.send('QUERY')
    def apply(self):
        try:v=self.values()
        except Exception as e:return messagebox.showerror('Settings',str(e))
        self.send('SET,'+','.join(map(str,v)))
    def recover(self):
        if not messagebox.askyesno('Recover a mismatched pair','Tune ONLY the USB board to the values in the form? Use this if the remote board restarted or the two boards lost synchronization. For a restarted remote, select Balanced first. Then use Read pair to check the link.'):return
        try:v=self.values()
        except Exception as e:return messagebox.showerror('Settings',str(e))
        self.send('LOCAL,'+','.join(map(str,v)))
    def poll(self):
        try:
            with open(self.base+'.events','rb') as f:
                f.seek(self.pos)
                for line in f:
                    if not line.endswith(b'\n'):break
                    self.pos+=len(line)
                    a=line.decode('ascii','replace').strip().split(',')
                    if a[1]=='EVENT':self.notice=a[2]
                    if a[1]=='CFG' and len(a)==20:
                        n=list(map(int,a[2:]));self.active=n[1:13];self.pending=bool(n[-1])
                        v=self.active
                        if not self.dirty or (not self.pending and self.notice.startswith(('Applied','Previous link'))):
                            self.fill(v);self.dirty=False
                        self.live.config(text='USB board %d   ·   %s   ·   %.3f MHz\nSF%d   /   %d kHz   /   4/%d   /   %d bytes'%(n[0],'Testing' if n[-2] else 'Idle',900+v[0]/1000,v[3],125<<v[4],4+v[5],v[6]))
        except (OSError,ValueError,IndexError):pass
        online=self.connected()
        note=self.notice if online else 'Waiting for the serial console. Controls need an active USB session.'
        if online and self.dirty and not self.pending:note+='   •   Edited values'
        self.note.config(text=note)
        self.action.config(state='normal' if online and not self.pending else 'disabled')
        self.frame.after(350,self.poll)
