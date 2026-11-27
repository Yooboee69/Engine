/**************************************************************************/
/*  html_export.h                                                         */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             VOXEL ENGINE                               */
/*                          MADE BY ANTISPIRAL                            */
/**************************************************************************/
/* Copyright (c) 2026-present ANTISPIRAL.                                 */
/* Licensed under the MIT license; see LICENSE.txt in the engine root.    */
/**************************************************************************/

#pragma once

// Engine-independent exporter: turns mesh buffers (+ optional PNG texture) into ONE self-contained
// HTML file with a WebGL viewer (orbit with mouse or touch, zoom with wheel or pinch, double-click
// to reset). No external scripts, fonts or network access are needed to open the result.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace HtmlExport {

inline std::string base64_encode(const uint8_t *p_data, size_t p_len) {
	static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	out.reserve((p_len + 2) / 3 * 4);
	for (size_t i = 0; i < p_len; i += 3) {
		const uint32_t b0 = p_data[i];
		const uint32_t b1 = i + 1 < p_len ? p_data[i + 1] : 0;
		const uint32_t b2 = i + 2 < p_len ? p_data[i + 2] : 0;
		const uint32_t v = (b0 << 16) | (b1 << 8) | b2;
		out.push_back(T[(v >> 18) & 63]);
		out.push_back(T[(v >> 12) & 63]);
		out.push_back(i + 1 < p_len ? T[(v >> 6) & 63] : '=');
		out.push_back(i + 2 < p_len ? T[v & 63] : '=');
	}
	return out;
}

inline std::string escape_html(const std::string &p_text) {
	std::string out;
	for (char c : p_text) {
		switch (c) {
			case '&':
				out += "&amp;";
				break;
			case '<':
				out += "&lt;";
				break;
			case '>':
				out += "&gt;";
				break;
			case '"':
				out += "&quot;";
				break;
			case '\'':
				out += "&#39;";
				break;
			default:
				out.push_back(c);
		}
	}
	return out;
}

struct Options {
	std::string title = "VOXEL ENGINE model";
	float base_color[3] = { 0.82f, 0.84f, 0.88f };
	bool auto_rotate = true;
	bool show_credit = true;
};

// p_positions / p_normals: xyz floats, p_uvs: uv floats (may be empty), p_indices: triangle list.
// p_png: optional PNG file bytes used as the albedo texture.
inline std::string build_html(const std::vector<float> &p_positions, const std::vector<float> &p_normals, const std::vector<float> &p_uvs,
		const std::vector<uint32_t> &p_indices, const uint8_t *p_png, size_t p_png_len, const Options &p_options) {
	const size_t vcount = p_positions.size() / 3;
	const bool has_uv = p_uvs.size() == vcount * 2 && vcount > 0;
	const bool has_normals = p_normals.size() == p_positions.size();
	std::vector<float> normals = has_normals ? p_normals : std::vector<float>(p_positions.size(), 0.0f);
	std::vector<float> uvs = has_uv ? p_uvs : std::vector<float>(vcount * 2, 0.0f);

	std::string idx;
	const bool wide = vcount > 65535;
	if (wide) {
		idx = base64_encode((const uint8_t *)p_indices.data(), p_indices.size() * 4);
	} else {
		std::vector<uint16_t> narrow(p_indices.size());
		for (size_t i = 0; i < p_indices.size(); i++) {
			narrow[i] = (uint16_t)p_indices[i];
		}
		idx = base64_encode((const uint8_t *)narrow.data(), narrow.size() * 2);
	}
	const bool has_tex = p_png && p_png_len > 0;

	std::string h;
	h += "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">\n";
	h += "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1,maximum-scale=1\">\n";
	h += "<title>" + escape_html(p_options.title) + "</title>\n";
	h += "<style>html,body{margin:0;height:100%;background:#000;overflow:hidden;font-family:system-ui,sans-serif;color:#e8eaf0}"
		 "canvas{display:block;width:100%;height:100%;touch-action:none;cursor:grab}canvas:active{cursor:grabbing}"
		 "#t{position:fixed;left:16px;top:14px;font-size:15px;font-weight:600;letter-spacing:.04em;text-shadow:0 0 12px rgba(127,196,255,.6);pointer-events:none}"
		 "#c{position:fixed;right:14px;bottom:10px;font-size:11px;letter-spacing:.2em;opacity:.45;pointer-events:none}"
		 "#e{position:fixed;inset:0;display:none;align-items:center;justify-content:center;text-align:center;padding:24px}</style></head><body>\n";
	h += "<canvas id=\"gl\"></canvas><div id=\"t\">" + escape_html(p_options.title) + "</div>\n";
	if (p_options.show_credit) {
		h += "<div id=\"c\">VOXEL ENGINE &middot; MADE BY ANTISPIRAL</div>\n";
	}
	h += "<div id=\"e\">WebGL is not available in this browser.</div>\n<script>\n";
	h += "const D={vc:" + std::to_string(vcount) + ",wide:" + (wide ? "true" : "false") + ",auto:" + (p_options.auto_rotate ? "true" : "false") + ",base:[" +
			std::to_string(p_options.base_color[0]) + "," + std::to_string(p_options.base_color[1]) + "," + std::to_string(p_options.base_color[2]) + "],\n";
	h += "p:\"" + base64_encode((const uint8_t *)p_positions.data(), p_positions.size() * 4) + "\",\n";
	h += "n:\"" + base64_encode((const uint8_t *)normals.data(), normals.size() * 4) + "\",\n";
	h += "u:\"" + base64_encode((const uint8_t *)uvs.data(), uvs.size() * 4) + "\",\n";
	h += "i:\"" + idx + "\",\n";
	h += std::string("t:") + (has_tex ? "\"data:image/png;base64," + base64_encode(p_png, p_png_len) + "\"" : "null") + "};\n";
	h += R"JS(
const b64=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0)).buffer;
const cv=document.getElementById('gl');
const gl=cv.getContext('webgl',{antialias:true})||cv.getContext('experimental-webgl');
if(!gl){document.getElementById('e').style.display='flex';}else{
const P=new Float32Array(b64(D.p)),N=new Float32Array(b64(D.n)),U=new Float32Array(b64(D.u));
const I=D.wide?new Uint32Array(b64(D.i)):new Uint16Array(b64(D.i));
if(D.wide)gl.getExtension('OES_element_index_uint');
function sh(t,s){const o=gl.createShader(t);gl.shaderSource(o,s);gl.compileShader(o);return o;}
const pr=gl.createProgram();
gl.attachShader(pr,sh(gl.VERTEX_SHADER,`attribute vec3 p;attribute vec3 n;attribute vec2 u;uniform mat4 m;varying vec3 vn;varying vec2 vu;void main(){vn=n;vu=u;gl_Position=m*vec4(p,1.0);}`));
gl.attachShader(pr,sh(gl.FRAGMENT_SHADER,`precision mediump float;varying vec3 vn;varying vec2 vu;uniform sampler2D tx;uniform float ht;uniform vec3 bc;uniform vec3 ld;
void main(){vec3 n=normalize(vn);if(!gl_FrontFacing)n=-n;vec4 t=texture2D(tx,vu);vec3 al=mix(bc,t.rgb,ht*t.a);
float d=max(dot(n,normalize(ld)),0.0);float hemi=0.5+0.5*n.y;vec3 c=al*(0.22+0.28*hemi+0.75*d);
float rim=pow(1.0-abs(n.z),3.0)*0.12;gl_FragColor=vec4(c+rim,1.0);}`));
gl.linkProgram(pr);gl.useProgram(pr);
gl.frontFace(gl.CW); // engine meshes use clockwise front faces
function buf(t,d){const b=gl.createBuffer();gl.bindBuffer(t,b);gl.bufferData(t,d,gl.STATIC_DRAW);return b;}
function attr(n,d,sz){buf(gl.ARRAY_BUFFER,d);const l=gl.getAttribLocation(pr,n);gl.enableVertexAttribArray(l);gl.vertexAttribPointer(l,sz,gl.FLOAT,false,0,0);}
attr('p',P,3);attr('n',N,3);attr('u',U,2);buf(gl.ELEMENT_ARRAY_BUFFER,I);
const tex=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,tex);
gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,1,1,0,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array([255,255,255,255]));
gl.uniform1f(gl.getUniformLocation(pr,'ht'),0);
if(D.t){const im=new Image();im.onload=()=>{gl.bindTexture(gl.TEXTURE_2D,tex);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,im);
const pot=(im.width&(im.width-1))==0&&(im.height&(im.height-1))==0;
if(pot){gl.generateMipmap(gl.TEXTURE_2D);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);}
else{gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);}
gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);gl.uniform1f(gl.getUniformLocation(pr,'ht'),1);};im.src=D.t;}
gl.uniform3fv(gl.getUniformLocation(pr,'bc'),D.base);
gl.uniform3f(gl.getUniformLocation(pr,'ld'),0.5,0.9,0.6);
let lo=[1e9,1e9,1e9],hi=[-1e9,-1e9,-1e9];
for(let i=0;i<P.length;i+=3)for(let k=0;k<3;k++){lo[k]=Math.min(lo[k],P[i+k]);hi[k]=Math.max(hi[k],P[i+k]);}
const ct=[0,1,2].map(k=>(lo[k]+hi[k])/2);
const rad=Math.max(1e-3,0.5*Math.hypot(hi[0]-lo[0],hi[1]-lo[1],hi[2]-lo[2]));
const home={yaw:0.6,pit:0.35,dist:rad*2.6};let cam=Object.assign({},home),auto=D.auto,idle=0;
const mu=gl.getUniformLocation(pr,'m');
function mul(a,b){const o=new Float32Array(16);for(let c=0;c<4;c++)for(let r=0;r<4;r++){let s=0;for(let k=0;k<4;k++)s+=a[k*4+r]*b[c*4+k];o[c*4+r]=s;}return o;}
function frame(){const w=cv.clientWidth*devicePixelRatio|0,h=cv.clientHeight*devicePixelRatio|0;if(cv.width!==w||cv.height!==h){cv.width=w;cv.height=h;}
gl.viewport(0,0,w,h);gl.clearColor(0,0,0,1);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.enable(gl.DEPTH_TEST);
if(auto&&idle>60)cam.yaw+=0.006;idle++;
const cp=Math.cos(cam.pit),e=[ct[0]+cam.dist*cp*Math.sin(cam.yaw),ct[1]+cam.dist*Math.sin(cam.pit),ct[2]+cam.dist*cp*Math.cos(cam.yaw)];
let f=[ct[0]-e[0],ct[1]-e[1],ct[2]-e[2]];const fl=Math.hypot(...f);f=f.map(v=>v/fl);
let s=[f[1]*0-f[2]*1,f[2]*0-f[0]*0,f[0]*1-f[1]*0];s=[-f[2],0,f[0]];const sl=Math.hypot(...s);s=s.map(v=>v/sl);
const u=[s[1]*f[2]-s[2]*f[1],s[2]*f[0]-s[0]*f[2],s[0]*f[1]-s[1]*f[0]];
const V=new Float32Array([s[0],u[0],-f[0],0,s[1],u[1],-f[1],0,s[2],u[2],-f[2],0,-(s[0]*e[0]+s[1]*e[1]+s[2]*e[2]),-(u[0]*e[0]+u[1]*e[1]+u[2]*e[2]),(f[0]*e[0]+f[1]*e[1]+f[2]*e[2]),1]);
const ne=Math.max(rad*0.02,cam.dist-rad*2),fa=cam.dist+rad*2,t=1/Math.tan(0.4),a=w/h;
const Pm=new Float32Array([t/a,0,0,0,0,t,0,0,0,0,(fa+ne)/(ne-fa),-1,0,0,2*fa*ne/(ne-fa),0]);
gl.uniformMatrix4fv(mu,false,mul(Pm,V));
gl.drawElements(gl.TRIANGLES,I.length,D.wide?gl.UNSIGNED_INT:gl.UNSIGNED_SHORT,0);requestAnimationFrame(frame);}
const pt=new Map();let pd=0;
cv.addEventListener('pointerdown',e=>{cv.setPointerCapture(e.pointerId);pt.set(e.pointerId,[e.clientX,e.clientY]);idle=0;if(pt.size==2){const a=[...pt.values()];pd=Math.hypot(a[0][0]-a[1][0],a[0][1]-a[1][1]);}});
cv.addEventListener('pointermove',e=>{if(!pt.has(e.pointerId))return;const o=pt.get(e.pointerId);idle=0;
if(pt.size==1){cam.yaw-=(e.clientX-o[0])*0.008;cam.pit=Math.max(-1.5,Math.min(1.5,cam.pit+(e.clientY-o[1])*0.008));}
pt.set(e.pointerId,[e.clientX,e.clientY]);
if(pt.size==2){const a=[...pt.values()],d=Math.hypot(a[0][0]-a[1][0],a[0][1]-a[1][1]);if(pd>0)cam.dist=Math.max(rad*0.6,Math.min(rad*12,cam.dist*pd/d));pd=d;}});
const up=e=>{pt.delete(e.pointerId);pd=0;};cv.addEventListener('pointerup',up);cv.addEventListener('pointercancel',up);
cv.addEventListener('wheel',e=>{e.preventDefault();idle=0;cam.dist=Math.max(rad*0.6,Math.min(rad*12,cam.dist*Math.exp(e.deltaY*0.001)));},{passive:false});
cv.addEventListener('dblclick',()=>{cam=Object.assign({},home);idle=0;});
frame();}
)JS";
	h += "</script></body></html>\n";
	return h;
}

} // namespace HtmlExport
