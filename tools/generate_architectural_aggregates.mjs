// TERR-06.A standalone authoring prototype. No runtime integration.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const recipes = {
  "desk_office01": {
    "sourceTriangles": 3740,
    "sourceRevision": 5,
    "sourceBounds": [
      [
        -0.765,
        0.013,
        -0.39
      ],
      [
        0.765,
        0.782,
        0.39
      ]
    ],
    "sockets": {
      "socket_desktop": [
        0,
        0.762,
        0
      ],
      "socket_power": [
        0.4,
        0.64,
        -0.31
      ],
      "socket_data": [
        0.33,
        0.64,
        -0.31
      ]
    },
    "parts": [
      {
        "name": "plateau",
        "material": "wood_light",
        "lo": [
          -0.765,
          0.6965,
          -0.39
        ],
        "hi": [
          0.765,
          0.7735,
          0.39
        ],
        "yaw": 0
      },
      {
        "name": "pied_-1_-1",
        "material": "hero_metal_black",
        "lo": [
          -0.686,
          0.013,
          -0.32899999999999996
        ],
        "hi": [
          -0.614,
          0.704,
          -0.251
        ],
        "yaw": 0
      },
      {
        "name": "pied_-1_1",
        "material": "hero_metal_black",
        "lo": [
          -0.686,
          0.013,
          0.251
        ],
        "hi": [
          -0.614,
          0.704,
          0.32899999999999996
        ],
        "yaw": 0
      },
      {
        "name": "pied_1_-1",
        "material": "hero_metal_black",
        "lo": [
          0.614,
          0.013,
          -0.32899999999999996
        ],
        "hi": [
          0.686,
          0.704,
          -0.251
        ],
        "yaw": 0
      },
      {
        "name": "pied_1_1",
        "material": "hero_metal_black",
        "lo": [
          0.614,
          0.013,
          0.251
        ],
        "hi": [
          0.686,
          0.704,
          0.32899999999999996
        ],
        "yaw": 0
      },
      {
        "name": "caisson",
        "material": "hero_metal_black",
        "lo": [
          0.254,
          0.257,
          -0.2175
        ],
        "hi": [
          0.646,
          0.677,
          0.2175
        ],
        "yaw": 0
      },
      {
        "name": "facade_tiroirs",
        "material": "wood_oiled",
        "lo": [
          0.2675,
          0.2805,
          0.2175
        ],
        "hi": [
          0.6325,
          0.6015,
          0.244
        ],
        "yaw": 0
      }
    ]
  },
  "chair_ergonomic01": {
    "sourceTriangles": 1676,
    "sourceRevision": 4,
    "sourceBounds": [
      [
        -0.3778697807,
        0.005,
        -0.3259534913
      ],
      [
        0.3778697807,
        1.14,
        0.3927975432
      ]
    ],
    "sockets": {
      "socket_seat": [
        0,
        0.54,
        0.02
      ]
    },
    "parts": [
      {
        "name": "assise",
        "material": "fabric_dark",
        "lo": [
          -0.29,
          0.415,
          -0.225
        ],
        "hi": [
          0.29,
          0.565,
          0.305
        ],
        "yaw": 0
      },
      {
        "name": "dossier",
        "material": "fabric_blue",
        "lo": [
          -0.255,
          0.58,
          -0.265
        ],
        "hi": [
          0.255,
          1.14,
          -0.189
        ],
        "yaw": 0
      },
      {
        "name": "colonne",
        "material": "chrome",
        "lo": [
          -0.05,
          0.1,
          -0.05
        ],
        "hi": [
          0.05,
          0.46,
          0.05
        ],
        "yaw": 0
      },
      {
        "name": "branche_0",
        "material": "plastic_dark",
        "lo": [
          -0.033,
          0.055,
          0.015
        ],
        "hi": [
          0.033,
          0.13,
          0.348
        ],
        "yaw": 0
      },
      {
        "name": "branche_1",
        "material": "plastic_dark",
        "lo": [
          -0.033,
          0.055,
          0.015
        ],
        "hi": [
          0.033,
          0.13,
          0.348
        ],
        "yaw": 1.2566370614359172
      },
      {
        "name": "branche_2",
        "material": "plastic_dark",
        "lo": [
          -0.033,
          0.055,
          0.015
        ],
        "hi": [
          0.033,
          0.13,
          0.348
        ],
        "yaw": 2.5132741228718345
      },
      {
        "name": "branche_3",
        "material": "plastic_dark",
        "lo": [
          -0.033,
          0.055,
          0.015
        ],
        "hi": [
          0.033,
          0.13,
          0.348
        ],
        "yaw": 3.7699111843077517
      },
      {
        "name": "branche_4",
        "material": "plastic_dark",
        "lo": [
          -0.033,
          0.055,
          0.015
        ],
        "hi": [
          0.033,
          0.13,
          0.348
        ],
        "yaw": 5.026548245743669
      },
      {
        "name": "accoudoir_-1",
        "material": "plastic_dark",
        "lo": [
          -0.30250000000000005,
          0.665,
          -0.135
        ],
        "hi": [
          -0.24750000000000003,
          0.7325,
          0.155
        ],
        "yaw": 0
      },
      {
        "name": "accoudoir_1",
        "material": "plastic_dark",
        "lo": [
          0.24750000000000003,
          0.665,
          -0.135
        ],
        "hi": [
          0.30250000000000005,
          0.7325,
          0.155
        ],
        "yaw": 0
      },
      {
        "name": "montant_-1",
        "material": "plastic_dark",
        "lo": [
          -0.30000000000000004,
          0.46,
          0
        ],
        "hi": [
          -0.25,
          0.68,
          0.07
        ],
        "yaw": 0
      },
      {
        "name": "montant_1",
        "material": "plastic_dark",
        "lo": [
          0.25,
          0.46,
          0
        ],
        "hi": [
          0.30000000000000004,
          0.68,
          0.07
        ],
        "yaw": 0
      }
    ]
  },
  "monitor_24in01": {
    "sourceTriangles": 120,
    "sourceRevision": 6,
    "sourceBounds": [
      [
        -0.286,
        0.0105,
        -0.13
      ],
      [
        0.286,
        0.566,
        0.06
      ]
    ],
    "sockets": {
      "socket_power": [
        0.08,
        0.27,
        -0.035
      ],
      "socket_display": [
        0.09,
        0.27,
        -0.035
      ],
      "socket_vesa": [
        0,
        0.39,
        -0.026
      ]
    },
    "parts": [
      {
        "name": "coque",
        "material": "plastic_dark",
        "lo": [
          -0.286,
          0.218,
          -0.022
        ],
        "hi": [
          0.286,
          0.566,
          0.022
        ],
        "yaw": 0
      },
      {
        "name": "ecran",
        "material": "screen_black",
        "quad": [
          [
            -0.26,
            0.2535,
            0.032
          ],
          [
            0.26,
            0.2535,
            0.032
          ],
          [
            0.26,
            0.5465,
            0.032
          ],
          [
            -0.26,
            0.5465,
            0.032
          ]
        ]
      },
      {
        "name": "pied",
        "material": "steel_painted",
        "lo": [
          -0.028,
          0.034,
          -0.058
        ],
        "hi": [
          0.028,
          0.218,
          -0.002
        ],
        "yaw": 0
      },
      {
        "name": "base",
        "material": "steel_painted",
        "lo": [
          -0.125,
          0.0105,
          -0.13
        ],
        "hi": [
          0.125,
          0.0355,
          0.06
        ],
        "yaw": 0
      }
    ]
  }
};
const materials = {
  "wood_light": [
    [
      0.56,
      0.39,
      0.23,
      1
    ],
    0,
    0.58
  ],
  "wood_oiled": [
    [
      0.28,
      0.17,
      0.095,
      1
    ],
    0,
    0.56
  ],
  "hero_metal_black": [
    [
      0.038,
      0.041,
      0.045,
      1
    ],
    0.35,
    0.62
  ],
  "plastic_dark": [
    [
      0.045,
      0.052,
      0.065,
      1
    ],
    0.02,
    0.65
  ],
  "fabric_dark": [
    [
      0.17,
      0.2,
      0.21,
      1
    ],
    0,
    0.95
  ],
  "fabric_blue": [
    [
      0.085,
      0.16,
      0.2,
      1
    ],
    0,
    0.89
  ],
  "chrome": [
    [
      0.7,
      0.72,
      0.73,
      1
    ],
    0.96,
    0.18
  ],
  "plastic_mid": [
    [
      0.13,
      0.16,
      0.19,
      1
    ],
    0,
    0.58
  ],
  "steel_painted": [
    [
      0.2,
      0.23,
      0.26,
      1
    ],
    0.65,
    0.4
  ],
  "screen_black": [
    [
      0.012,
      0.017,
      0.025,
      1
    ],
    0.07,
    0.19
  ]
};
function buildGlb(name,placements,recipes,materials,includeSockets=false){
 const g={asset:{version:"2.0",generator:"OASIS TERR-06.A aggregate prototype v1"},scene:0,scenes:[{nodes:[]}],nodes:[],meshes:[],materials:[],accessors:[],bufferViews:[],buffers:[{byteLength:0}]};
 const bytes=[], groups=new Map();let triangles=0;
 const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
 const sub=(a,b)=>a.map((v,i)=>v-b[i]);
 const rot=(p,yaw)=>[Math.cos(yaw)*p[0]+Math.sin(yaw)*p[2],p[1],-Math.sin(yaw)*p[0]+Math.cos(yaw)*p[2]];
 const face=(group,verts)=>{const n=cross(sub(verts[1],verts[0]),sub(verts[2],verts[0]));const len=Math.hypot(...n);if(!(len>1e-10))throw Error("degenerate face");const i=group.p.length/3;for(const v of verts)group.p.push(...v);for(let k=0;k<4;k++)group.n.push(...n.map(x=>x/len));group.uv.push(0,0,1,0,1,1,0,1);group.i.push(i,i+1,i+2,i,i+2,i+3);triangles+=2};
 for(const place of placements){
  const rec=recipes[place.asset];if(!rec)throw Error("unknown prototype "+place.asset);
  const t=place.translation??[0,0,0],s=place.scale??[1,1,1],yaw=place.yaw??0;
  if(t.length!==3||s.length!==3||!t.every(Number.isFinite)||!s.every(x=>Number.isFinite(x)&&x>0)||!Number.isFinite(yaw))throw Error("invalid transform");
  for(const part of rec.parts){
   if(!materials[part.material])throw Error("unknown material");
   if(!groups.has(part.material))groups.set(part.material,{p:[],n:[],uv:[],i:[]});
   const group=groups.get(part.material);
   const tx=p=>rot(rot(p,part.yaw??0).map((v,i)=>v*s[i]),yaw).map((v,i)=>v+t[i]);
   if(part.quad){face(group,part.quad.map(tx));continue}
   const [x,y,z]=part.lo,[X,Y,Z]=part.hi;
   const corners=[[x,y,z],[X,y,z],[X,Y,z],[x,Y,z],[x,y,Z],[X,y,Z],[X,Y,Z],[x,Y,Z]].map(tx);
   for(const f of [[0,3,2,1],[4,5,6,7],[0,4,7,3],[1,2,6,5],[0,1,5,4],[3,7,6,2]])face(group,f.map(i=>corners[i]));
  }
 }
 const pad=()=>{while(bytes.length%4)bytes.push(0)};
 function accessor(values,type,size,target,bounds=false){
  pad();const offset=bytes.length,buf=new ArrayBuffer(values.length*4),v=new DataView(buf);
  values.forEach((x,i)=>type===5126?v.setFloat32(i*4,x,true):v.setUint32(i*4,x,true));
  for(const b of new Uint8Array(buf))bytes.push(b);
  const view=g.bufferViews.push({buffer:0,byteOffset:offset,byteLength:buf.byteLength,target})-1;
  const a={bufferView:view,componentType:type,count:values.length/size,type:["","SCALAR","VEC2","VEC3"][size]};
  if(bounds){a.min=Array(size).fill(Infinity);a.max=Array(size).fill(-Infinity);values.forEach((v,i)=>{const j=i%size;a.min[j]=Math.min(a.min[j],Math.fround(v));a.max[j]=Math.max(a.max[j],Math.fround(v))})}
  return g.accessors.push(a)-1;
 }
 const totalBounds={min:[Infinity,Infinity,Infinity],max:[-Infinity,-Infinity,-Infinity]};
 for(const [mat,p] of groups){
  const m=materials[mat],mi=g.materials.push({name:mat,pbrMetallicRoughness:{baseColorFactor:m[0],metallicFactor:m[1],roughnessFactor:m[2]}})-1;
  if(p.i.some(i=>i>=p.p.length/3)||p.i.length%3)throw Error("invalid indices");
  const pos=accessor(p.p,5126,3,34962,true);
  for(let a=0;a<3;a++){totalBounds.min[a]=Math.min(totalBounds.min[a],g.accessors[pos].min[a]);totalBounds.max[a]=Math.max(totalBounds.max[a],g.accessors[pos].max[a])}
  const mesh=g.meshes.push({name:name+"_"+mat,primitives:[{attributes:{POSITION:pos,NORMAL:accessor(p.n,5126,3,34962),TEXCOORD_0:accessor(p.uv,5126,2,34962)},indices:accessor(p.i,5125,1,34963),material:mi,mode:4}]})-1;
  g.scenes[0].nodes.push(g.nodes.push({name:mat,mesh})-1);
 }
 if(includeSockets){for(const [socket,translation] of Object.entries(recipes[placements[0].asset].sockets))g.scenes[0].nodes.push(g.nodes.push({name:socket,translation})-1)}
 pad();g.buffers[0].byteLength=bytes.length;
 const json=JSON.stringify(g);const js=Array.from(json,c=>c.charCodeAt(0));while(js.length%4)js.push(32);
 const out=new Uint8Array(28+js.length+bytes.length),v=new DataView(out.buffer);
 for(const [o,x] of [[0,0x46546c67],[4,2],[8,out.length],[12,js.length],[16,0x4e4f534a],[20+js.length,bytes.length],[24+js.length,0x004e4942]])v.setUint32(o,x,true);
 out.set(js,20);out.set(bytes,28+js.length);
 // Structural validation of the serialized GLB, including all buffer views.
 if(v.getUint32(8,true)!==out.length||g.bufferViews.some(b=>b.byteOffset+b.byteLength>bytes.length)||!triangles)throw Error("GLB validation");
 return {out,triangles,routes:groups.size,bounds:totalBounds};
}
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const output=path.join(root,'assets/packs/oasis_mg2_v1/aggregates');
fs.mkdirSync(output,{recursive:true});
// Optional placements JSON: [{asset, translation:[x,y,z], yaw:radians, scale:[sx,sy,sz]}].
// Explicit coordinates in metres in glTF axes, not guessed OASIS world placements.
// Output is a collective mesh grouped by material, not a runtime cut.
if(process.argv[2]){
 const placements=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
 if(!Array.isArray(placements)||!placements.length)throw Error('expected placements array');
 const r=buildGlb('architectural_aggregate',placements,recipes,materials);
 const target=process.argv[3];if(!target)throw Error('provide explicit output GLB path');
 fs.writeFileSync(target,r.out);console.log(JSON.stringify({triangles:r.triangles,materialRoutes:r.routes,bounds:r.bounds}));
}else for(const asset of Object.keys(recipes)){
 const r=buildGlb(asset,[{asset}],recipes,materials,true);
 fs.writeFileSync(path.join(output,asset+'_aggregate.glb'),r.out);
 console.log(asset,JSON.stringify({triangles:r.triangles,materialRoutes:r.routes,bounds:r.bounds,bytes:r.out.length}));
}
