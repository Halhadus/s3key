#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import queue,threading
from config import WORKSPACE
APDU=(('header','APDU header','','text'),('--input','Input file','','open'),('--output','Output file','','save'))
COMMANDS={
    'fido':{'health':(),'info':(),'credentials':(),'set-pin':(),'change-pin':(),'delete':(('credential_id','Credential ID, hex','','text'),),'always-uv':(('value','Always UV','on',('on','off')),),'minimum-pin':(('length','Minimum PIN length','8','text'),),'update':(('bundle','Signed update bundle','','open'),),'reset':()},
    'openpgp':{'info':(),'apdu':APDU},
    'piv':{'info':(),'generate':(('slot','Slot, hex','9c','text'),('--algorithm','Algorithm','p256',('rsa1024','rsa2048','rsa3072','rsa4096','p256','p384','ed25519','x25519')),('--pin-policy','PIN policy','once',('never','once','always')),('--touch','Require touch',True,'flag'),('--management-algorithm','Management algorithm','3des',('3des','aes128','aes192','aes256')),('--output','Public key file','','save')),'apdu':APDU},
    'oath':{'info':(),'list':(),'calculate':(('name','Account name','','text'),),'add':(('name','Account name','','text'),('--type','Type','totp',('totp','hotp')),('--algorithm','Algorithm','sha1',('sha1','sha256','sha512')),('--digits','Digits','6',('6','7','8')),('--counter','Initial HOTP counter','0','text'),('--touch','Require touch',True,'flag')),'delete':(('name','Account name','','text'),),'password':(),'reset':()}}
def command_args(application,action,values,connection=''):
    fields=COMMANDS[application][action];known={field[0] for field in fields}
    if set(values)-known:raise ValueError('Unknown command parameter')
    args=[] if application=='fido' else [application]
    if connection:args+=['--path' if application=='fido' else '--reader',connection]
    args.append(action)
    for name,label,default,kind in fields:
        value=values.get(name,default)
        if kind=='flag':
            if not isinstance(value,bool):raise ValueError('Invalid flag: '+label)
            if value:args.append(name)
        else:
            value=str(value)
            if isinstance(kind,tuple) and value not in kind:raise ValueError('Invalid selection: '+label)
            if not value and (not name.startswith('--') or action=='generate' and name=='--output'):raise ValueError(label+' is required')
            if value:args+=([name,value] if name.startswith('--') else [value])
    return args
def invoke(application,args,ask,emit):
    if application=='fido':from device import main
    else:from card import main
    main(args,ask,emit)
def main():
    try:import tkinter as tk;from tkinter import ttk,messagebox,simpledialog,filedialog
    except ImportError:raise SystemExit('Tkinter is required: install tk on Arch Linux or python3-tk on Debian/Ubuntu')
    try:root=tk.Tk()
    except tk.TclError as error:raise SystemExit('Cannot open the desktop display: '+str(error))
    root.title('S3Key');root.geometry('860x680');root.columnconfigure(1,weight=1);root.rowconfigure(5,weight=1);events=queue.Queue();busy=False;inputs={}
    application=tk.StringVar(value='fido');action=tk.StringVar(value='health');connection=tk.StringVar();status=tk.StringVar(value='Ready')
    ttk.Label(root,text='Application').grid(row=0,column=0,padx=10,pady=6,sticky='w');apps=ttk.Combobox(root,textvariable=application,values=tuple(COMMANDS),state='readonly');apps.grid(row=0,column=1,padx=10,pady=6,sticky='ew')
    ttk.Label(root,text='Device path / PC/SC reader').grid(row=1,column=0,padx=10,pady=6,sticky='w');ttk.Entry(root,textvariable=connection).grid(row=1,column=1,padx=10,pady=6,sticky='ew')
    ttk.Label(root,text='Action').grid(row=2,column=0,padx=10,pady=6,sticky='w');actions=ttk.Combobox(root,textvariable=action,state='readonly');actions.grid(row=2,column=1,padx=10,pady=6,sticky='ew')
    form=ttk.Frame(root);form.grid(row=3,column=0,columnspan=2,padx=10,pady=6,sticky='ew');form.columnconfigure(1,weight=1)
    output=tk.Text(root,wrap='word',state='disabled');output.grid(row=5,column=0,columnspan=2,padx=10,pady=6,sticky='nsew');ttk.Label(root,textvariable=status).grid(row=6,column=0,columnspan=2,padx=10,pady=6,sticky='w')
    def show(value):output.configure(state='normal');output.insert('end',str(value)+'\n');output.see('end');output.configure(state='disabled')
    def browse(variable,kind):
        path=(filedialog.askopenfilename if kind=='open' else filedialog.asksaveasfilename)(parent=root,initialdir=str(WORKSPACE/'packages'))
        if path:variable.set(path)
    def fields(event=None):
        inputs.clear()
        for child in form.winfo_children():child.destroy()
        for row,(name,label,default,kind) in enumerate(COMMANDS[application.get()][action.get()]):
            variable=tk.BooleanVar(value=default) if kind=='flag' else tk.StringVar(value=default);inputs[name]=variable;ttk.Label(form,text=label).grid(row=row,column=0,padx=4,pady=3,sticky='w')
            widget=ttk.Checkbutton(form,variable=variable) if kind=='flag' else ttk.Combobox(form,textvariable=variable,values=kind,state='readonly') if isinstance(kind,tuple) else ttk.Entry(form,textvariable=variable);widget.grid(row=row,column=1,padx=4,pady=3,sticky='ew')
            if kind in ('open','save'):ttk.Button(form,text='Browse',command=lambda v=variable,k=kind:browse(v,k)).grid(row=row,column=2,padx=4,pady=3)
    def select(event=None):actions.configure(values=tuple(COMMANDS[application.get()]));action.set(next(iter(COMMANDS[application.get()])));fields()
    def ask(prompt):
        reply=queue.Queue(maxsize=1);events.put(('prompt',(prompt,reply)));value=reply.get()
        if value is None:raise RuntimeError('Operation cancelled')
        return value
    def worker(app,args):
        try:invoke(app,args,ask,lambda value:events.put(('output',value)))
        except (Exception,SystemExit) as error:events.put(('error',str(error)))
        else:events.put(('output','Completed'))
        finally:events.put(('done',None))
    def run():
        nonlocal busy
        if busy:return
        try:args=command_args(application.get(),action.get(),{name:variable.get() for name,variable in inputs.items()},connection.get())
        except ValueError as error:messagebox.showerror('S3Key',str(error),parent=root);return
        if action.get() in ('reset','delete') and not messagebox.askokcancel('S3Key','Confirm '+application.get()+' '+action.get()+'?',parent=root):return
        busy=True;start.configure(state='disabled');apps.configure(state='disabled');actions.configure(state='disabled');output.configure(state='normal');output.delete('1.0','end');output.configure(state='disabled');status.set('Device operation running; complete any requested touch');threading.Thread(target=worker,args=(application.get(),args),daemon=True).start()
    def poll():
        nonlocal busy
        while True:
            try:kind,value=events.get_nowait()
            except queue.Empty:break
            if kind=='prompt':prompt,reply=value;reply.put(simpledialog.askstring('S3Key',prompt,show='*',parent=root))
            elif kind=='error':show('Error: '+value)
            elif kind=='output':show(value)
            elif kind=='done':busy=False;start.configure(state='normal');apps.configure(state='readonly');actions.configure(state='readonly');status.set('Ready')
        root.after(50,poll)
    def close():
        if busy:messagebox.showinfo('S3Key','Finish the current device operation before closing.',parent=root)
        else:root.destroy()
    start=ttk.Button(root,text='Run',command=run);start.grid(row=4,column=0,columnspan=2,padx=10,pady=6);apps.bind('<<ComboboxSelected>>',select);actions.bind('<<ComboboxSelected>>',fields);root.protocol('WM_DELETE_WINDOW',close);select();root.after(50,poll);root.mainloop()
if __name__=='__main__':main()
