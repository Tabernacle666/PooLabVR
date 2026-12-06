// PC02: native VGA scanout over a binary pipe, no browser or display server.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {gzipSync,gunzipSync} from 'node:zlib';
import {createInterface} from 'node:readline';
import {once} from 'node:events';
const here=path.dirname(fileURLToPath(import.meta.url));
console.log=console.info=console.debug=console.warn=(...v)=>console.error(...v);
globalThis.ImageData=class{constructor(data,width,height){this.data=data;this.width=width;this.height=height;}};
const {V86}=await import('./v86/build/libv86.mjs');
const wasmBytes=fs.readFileSync(path.join(here,'v86/build/v86.wasm'));
const wasm=await WebAssembly.compile(wasmBytes);
const ab=b=>b.buffer.slice(b.byteOffset,b.byteOffset+b.byteLength);
const bios=fs.readFileSync(path.join(here,'seabios.bin'));
const vgabios=fs.readFileSync(path.join(here,'vgabios.bin'));
const masterPath=path.join(here,'..','master.img');
const cdPath=path.join(here,'xwoaf_rebuild4.iso');
// A real bootable Linux/X11 image is the default. Never silently boot the
// diagnostic sector if the Linux download failed. The 1994 raw disk overrides it.
const historical=fs.existsSync(masterPath);
const probe=process.env.OASIS_PC_VGA_PROBE==='1';
const kind=probe?'probe':historical?'disk':'xwoaf';
const master=probe?Buffer.alloc(1440*1024):fs.readFileSync(historical?masterPath:cdPath);
if(probe){
    const boot=Buffer.from(fs.readFileSync(path.join(here,'probe.hex'),'utf8').trim(),'hex');
    boot.copy(master);master[510]=0x55;master[511]=0xaa;
}
if(master.length%512||master.length>128*1024*1024)throw Error('Invalid guest image size');
if(kind==='xwoaf'&&master.length!==2205696)throw Error('Invalid Xwoaf ISO size');
// The bundled guest is offline. Its stock rc script retries DHCP
// indefinitely on an empty network, before it starts the console.
function xwoafBoot(iso){
    const sector=2048,root=16*sector+156;
    const directory=iso.readUInt32LE(root+2)*sector;
    const end=directory+iso.readUInt32LE(root+10);
    let entry=directory;
    for(;entry<end&&iso[entry];entry+=iso[entry]){
        const filename=iso.toString('ascii',entry+33,entry+33+iso[entry+32]);
        if(filename==='IMAGE.GZ;1')break;
    }
    if(entry>=end||!iso[entry])throw Error('Missing Xwoaf ramdisk');
    const start=iso.readUInt32LE(entry+2)*sector;
    const bytes=iso.readUInt32LE(entry+10);
    const rootfs=gunzipSync(iso.subarray(start,start+bytes),{maxOutputLength:16*1024*1024});
    const replace=(oldText,newText)=>{
        const offset=rootfs.indexOf(oldText);
        if(offset<0||rootfs.indexOf(oldText,offset+oldText.length)>=0||newText.length>oldText.length)
            throw Error('Unexpected Xwoaf startup scripts');
        rootfs.write(newText.padEnd(oldText.length),offset,'ascii');
    };
    // Replace the stock DHCP sequence with an offline, noninteractive
    // X11 session on tty1. Keep the guest's own X server and window manager.
    const networkStart=rootfs.indexOf('# Set up to start the network interface card:');
    const networkEnd=rootfs.indexOf('!!!"',networkStart);
    if(networkStart<0||networkEnd<0||networkEnd-networkStart>512)throw Error('Unexpected Xwoaf rc script');
    replace(rootfs.toString('ascii',networkStart,networkEnd+4),
        "cat >/bin/oasis-x <<'EOF'\n#!/bin/sh\n"+
        "export HOME=/root PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/X11R6/bin\n"+
        "cd /root\nexec xinit /root/.xinitrc -- -screen 800x600x16 -mouse /dev/psaux,5 -s 0\n"+
        "EOF\nchmod +x /bin/oasis-x\n");
    replace('tty1::respawn:/sbin/getty -n -l /bin/autologinroot 38400 tty1',
        'tty1::respawn:/bin/oasis-x\n#');
    const ramdisk=gzipSync(rootfs,{level:9});
    const disc=Buffer.alloc(iso.length+Math.ceil(ramdisk.length/sector)*sector);
    iso.copy(disc);ramdisk.copy(disc,iso.length);
    const both=(at,value)=>{disc.writeUInt32LE(value,at);disc.writeUInt32BE(value,at+4);};
    both(entry+2,iso.length/sector);
    both(entry+10,ramdisk.length);
    both(16*sector+80,disc.length/sector);
    return disc;
}
const boot=kind==='xwoaf'?xwoafBoot(master):master;
const memory=kind==='xwoaf'?16*1024*1024:8*1024*1024;
const video=kind==='xwoaf'?2*1024*1024:512*1024;
const fingerprint=createHash('sha256').update(master).update(bios).update(vgabios).update(wasmBytes)
    .update(kind+':'+memory+':'+video+(boot?':offline-x11-v3':'')).digest('hex').slice(0,24);
console.error('PC03 guest',kind,'image bytes',master.length,'RAM',memory,'VRAM',video);
const saves=path.join(process.argv[2],fingerprint);
fs.mkdirSync(saves,{recursive:true});
const sleep=ms=>new Promise(r=>setTimeout(r,ms));
function attachVga(emu){
    const screen=emu.screen_adapter,vga=emu.v86?.cpu?.devices?.vga;
    if(!screen||!vga||typeof vga.screen_fill_buffer!=='function'||!emu.bus?.send)
        throw Error('Unsupported v86 VGA ABI');
    let graphical=false,w=0,h=0,pixels=Buffer.alloc(0),cols=0,rows=0,cells=new Uint32Array(0);
    let font=new Uint8Array(65536),fontH=16,fontW=8,doubleW=false,copy8=false,pageA=0,pageB=0;
    let cursorRow=-1,cursorCol=-1,cursorStart=0,cursorEnd=0,cursorVisible=false;
    function resize(width,height){
        if(width<1||height<1||width>1440||height>1080){w=h=0;pixels=Buffer.alloc(0);return;}
        if(width===w&&height===h)return;
        w=width;h=height;pixels=Buffer.alloc(w*h*4);
        for(let i=3;i<pixels.length;i+=4)pixels[i]=255;
    }
    screen.FLAG_BLINKING=1;screen.FLAG_FONT_PAGE_B=2;
    screen.set_mode=mode=>{if(graphical!==!!mode){graphical=!!mode;w=h=0;pixels=Buffer.alloc(0);}};
    screen.set_size_graphical=(width,height)=>resize(width,height);
    screen.clear_screen=()=>{pixels.fill(0);for(let i=3;i<pixels.length;i+=4)pixels[i]=255;};
    screen.clear_text_state=()=>{cols=rows=0;cells=new Uint32Array(0);};
    screen.set_size_text=(c,r)=>{
        if(c===cols&&r===rows)return;
        if(c<1||r<1||c>180||r>100){cols=rows=0;cells=new Uint32Array(0);return;}
        cols=c;rows=r;cells=new Uint32Array(c*r*4);
    };
    screen.put_char=(r,c,chr,flags,bg,fg)=>{
        if(r>=0&&r<rows&&c>=0&&c<cols)cells.set([chr,flags,bg,fg],(r*cols+c)*4);
    };
    screen.set_font_bitmap=(height,width9,widthDouble,copy,bitmap)=>{
        fontH=height;fontW=widthDouble?16:width9?9:8;doubleW=widthDouble;copy8=copy;font=new Uint8Array(bitmap);
    };
    screen.set_font_page=(a,b)=>{pageA=a;pageB=b;};
    screen.update_cursor=(r,c)=>{cursorRow=r;cursorCol=c;};
    screen.update_cursor_scanline=(s,e,visible)=>{cursorStart=s;cursorEnd=e;cursorVisible=visible;};
    // VGA layer pixels are directly backed by WASM memory.
    screen.update_buffer=layers=>{
        if(!graphical)return;
        for(const layer of layers){
            const img=layer.image_data;
            if(!img?.data?.byteLength)continue;
            const data=Buffer.from(img.data.buffer,img.data.byteOffset,img.data.byteLength);
            const x0=Math.max(0,-layer.screen_x,-layer.buffer_x),y0=Math.max(0,-layer.screen_y,-layer.buffer_y);
            const x1=Math.min(layer.buffer_width,w-layer.screen_x,img.width-layer.buffer_x);
            const y1=Math.min(layer.buffer_height,h-layer.screen_y,img.height-layer.buffer_y);
            if(x1<=x0||y1<=y0)continue;
            for(let y=y0;y<y1;y++){
                const src=((layer.buffer_y+y)*img.width+layer.buffer_x+x0)*4;
                const dst=((layer.screen_y+y)*w+layer.screen_x+x0)*4;
                data.copy(pixels,dst,src,src+(x1-x0)*4);
            }
        }
    };
    screen.get_text_screen=()=>Array.from({length:rows},(_,r)=>{
        let line='';for(let c=0;c<cols;c++)line+=String.fromCharCode(cells[(r*cols+c)*4]&255);
        return line;
    });
    screen.set_size_text(80,25);
    vga.complete_redraw?.();vga.set_font_bitmap?.(true);
    return ()=>{
        vga.screen_fill_buffer();
        if(!graphical){
            resize(cols*fontW,rows*fontH);
            const blink=(Math.floor(Date.now()/500)&1)===0;
            for(let r=0;r<rows;r++)for(let c=0;c<cols;c++){
                const i=(r*cols+c)*4,chr=cells[i],flags=cells[i+1],page=flags&2?pageB:pageA;
                for(let y=0;y<fontH;y++){
                    const bits=font[(page*256+chr)*32+y]||0;
                    const cursor=cursorVisible&&blink&&r===cursorRow&&c===cursorCol&&y>=cursorStart&&y<=cursorEnd;
                    for(let x=0;x<fontW;x++){
                        const bit=doubleW?x>>1:x;
                        const on=cursor||(!(flags&1)||blink)&&(bit<8?!!(bits&(128>>bit)):copy8&&chr>=0xc0&&chr<=0xdf&&!!(bits&1));
                        const color=cells[i+(on?3:2)],out=((r*fontH+y)*w+c*fontW+x)*4;
                        pixels[out]=(color>>>16)&255;pixels[out+1]=(color>>>8)&255;
                        pixels[out+2]=color&255;pixels[out+3]=255;
                    }
                }
            }
        }
        return {w,h,pixels,graphical};
    };
}
let vm=null,scanout=null,key='',last=null,buttons=0,ran=false;
const saveFile=k=>path.join(saves,k+'.state.gz');
async function closeGuest(){
    if(!vm)return;
    vm.bus.send('mouse-click',[false,false,false]);
    await vm.stop();
    if(ran){
        const state=await vm.save_state(); // synchronous disk buffer included
        const file=saveFile(key),temp=file+'.tmp';
        fs.writeFileSync(temp,gzipSync(Buffer.from(state),{level:1}));
        fs.renameSync(temp,file);
        console.error('PC02 saved',key,fs.statSync(file).size,'bytes');
    }
    await vm.destroy();vm=null;scanout=null;key='';last=null;buttons=0;ran=false;
}
async function openGuest(k){
    if(!/^\d+\.\d+$/.test(k))throw Error('Invalid workstation identity');
    const disk={buffer:ab(boot),async:false};
    const candidate=new V86({
        wasm_fn:async env=>(await WebAssembly.instantiate(wasm,env)).exports,
        bios:{buffer:ab(bios)},vga_bios:{buffer:ab(vgabios)},
        ...(kind==='probe'?{fda:disk}:kind==='disk'?{hda:disk}:{cdrom:disk}),
        memory_size:memory,vga_memory_size:video,
        autostart:false,disable_keyboard:true,disable_mouse:true,disable_speaker:true,fastboot:true
    });
    await new Promise((resolve,reject)=>{
        const timeout=setTimeout(()=>reject(Error('v86 ready timeout')),12000);
        candidate.add_listener('emulator-ready',()=>{clearTimeout(timeout);resolve();});
    });
    scanout=attachVga(candidate);
    const file=saveFile(k),initial=path.join(here,'..','master.state.gz');
    const restored=fs.existsSync(file)||(kind==='disk'&&fs.existsSync(initial));
    if(restored){
        const state=gunzipSync(fs.readFileSync(fs.existsSync(file)?file:initial),{maxOutputLength:160*1024*1024});
        await candidate.restore_state(ab(state));
    }
    vm=candidate;key=k;last=null;buttons=0;
    console.error('PC03 selected',key,kind,restored?'restored':'cold boot');
    // The cold guest can start booting during the seat transition.
    if(!restored){await vm.run();ran=true;}
}
async function send(frame){
    const header=Buffer.alloc(16);header.writeUInt32LE(0x3243504f,0);
    if(frame){header.writeUInt32LE(frame.w,4);header.writeUInt32LE(frame.h,8);header.writeUInt32LE(frame.pixels.length,12);}
    if(!process.stdout.write(header))await once(process.stdout,'drain');
    if(frame&&!process.stdout.write(frame.pixels))await once(process.stdout,'drain');
}
async function step(command){
    const next=command.key||'';
    if(next!==key){await closeGuest();if(next)await openGuest(next);}
    if(!vm||!command.awake){
        if(vm&&vm.is_running()){vm.bus.send('mouse-click',[false,false,false]);buttons=0;await vm.stop();}
        last=null;await send(null);return;
    }
    if(!vm.is_running()){await vm.run();ran=true;await sleep(8);}
    for(const [dx0,dy0,b] of command.events||[]){
        let dx=Math.max(-2048,Math.min(2048,dx0)),dy=Math.max(-2048,Math.min(2048,dy0));
        if(b!==buttons){buttons=b;vm.bus.send('mouse-click',[!!(b&1),false,!!(b&2)]);}
        while(Math.abs(dx)>.01||Math.abs(dy)>.01){
            const x=Math.max(-127,Math.min(127,dx)),y=Math.max(-127,Math.min(127,dy));
            vm.bus.send('mouse-delta',[x,-y]);dx-=x;dy-=y;
        }
    }
    const frame=scanout();
    if(frame.w&&frame.h&&(!last||last.w!==frame.w||last.h!==frame.h||!last.pixels.equals(frame.pixels))){
        last={w:frame.w,h:frame.h,pixels:Buffer.from(frame.pixels)};await send(last);
    }else await send(null);
}
console.error('PC02 resident: v86 WASM compiled; no guest running');
try{
    for await(const line of createInterface({input:process.stdin,crlfDelay:Infinity})){
        if(line==='quit')break;
        try{await step(JSON.parse(line));}
        catch(e){console.error('PC02 error',e);await send(null);break;}
    }
}finally{await closeGuest();process.stdin.destroy();console.error('PC03 guest saved; worker exiting');}
