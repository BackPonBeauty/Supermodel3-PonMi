// 2D / 3D map: floors and walls by WebGL, the dots by a 2D canvas on top. x = right, z = down the page, y = up (metres)
(function(){
'use strict';
var $=function(i){return document.getElementById(i)},gc=$('gl'),tc=$('top'),g2=tc.getContext('2d');
var order=[7,3,4,6,5],stage=7,area=75,players=1,mode='2d',sel=-1,pts=[],box=null,mesh=null,cam={};
var COL={low:'#9fc3ee',mid:'#ffab4a',boss:'#ff4257',sp:'#ffd23c',ex:'#5fe08a'};
function esc(s){return String(s).replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]})}
/* ---- GL ---- */
var gl=gc.getContext('webgl',{antialias:true}),prog,uM,aP,aC,buf;
function init(){
  function sh(t,s){var o=gl.createShader(t);gl.shaderSource(o,s);gl.compileShader(o);return o}
  prog=gl.createProgram();
  gl.attachShader(prog,sh(gl.VERTEX_SHADER,'attribute vec3 p;attribute vec4 c;uniform mat4 m;varying vec4 v;void main(){v=c;gl_Position=m*vec4(p,1.);}'));
  gl.attachShader(prog,sh(gl.FRAGMENT_SHADER,'precision mediump float;varying vec4 v;void main(){gl_FragColor=vec4(v.rgb*v.a,v.a);}'));
  gl.linkProgram(prog);gl.useProgram(prog);uM=gl.getUniformLocation(prog,'m');aP=gl.getAttribLocation(prog,'p');aC=gl.getAttribLocation(prog,'c');
  buf=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,buf);gl.enableVertexAttribArray(aP);gl.enableVertexAttribArray(aC);
  gl.vertexAttribPointer(aP,3,gl.FLOAT,false,28,0);gl.vertexAttribPointer(aC,4,gl.FLOAT,false,28,12);
  gl.enable(gl.DEPTH_TEST);gl.depthFunc(gl.LEQUAL);gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA);gl.clearColor(.102,.125,.161,1)}
if(gl){init();gc.addEventListener('webglcontextlost',function(e){e.preventDefault()});gc.addEventListener('webglcontextrestored',function(){init();build()})}
function build(){
  var M=MAPS[stage],b=box,o=[],lo=1e9,hi=-1e9,i,f=M.f,w=M.w;
  function inside(x0,z0,x1,z1,y){return x1>b.x0&&x0<b.x1&&z1>b.z0&&z0<b.z1&&y<=b.y1}
  for(i=0;i<f.length;i+=4){var X=M.x0+f[i],Z=M.z0+f[i+1],Y=f[i+3]/4;if(inside(X,Z,X+f[i+2],Z+1,Y)){if(Y<lo)lo=Y;if(Y>hi)hi=Y}}
  if(hi-lo<1)hi=lo+1;
  function q(a,b2,c,d,r,g,bl,al){[a,b2,c,a,c,d].forEach(function(v){o.push(v[0],v[1],v[2],r,g,bl,al)})}
  for(i=0;i<f.length;i+=4){
    var x=Math.max(M.x0+f[i],b.x0),x2=Math.min(M.x0+f[i]+f[i+2],b.x1),z=M.z0+f[i+1],y=f[i+3]/4;
    if(!inside(x,z,x2,z+1,y)||x2<=x)continue;
    var t=(y-lo)/(hi-lo),r=.20+.42*t,g=.27+.42*t,bl=.36+.38*t,z2=z+1,d=y-.35;
    q([x,y,z],[x2,y,z],[x2,y,z2],[x,y,z2],r,g,bl,1);
    q([x,y,z2],[x2,y,z2],[x2,d,z2],[x,d,z2],r*.62,g*.62,bl*.62,1);q([x,y,z],[x2,y,z],[x2,d,z],[x,d,z],r*.55,g*.55,bl*.55,1);
    q([x,y,z],[x,y,z2],[x,d,z2],[x,d,z],r*.72,g*.72,bl*.72,1);q([x2,y,z],[x2,y,z2],[x2,d,z2],[x2,d,z],r*.72,g*.72,bl*.72,1)}
  var nf=o.length/7;
  var L=[];
  for(i=0;i<w.length;i+=6){var ax=w[i]/4,az=w[i+1]/4,bx=w[i+2]/4,bz=w[i+3]/4,wy=w[i+4]/4,wh=w[i+5]/4;
    if(!inside(Math.min(ax,bx),Math.min(az,bz),Math.max(ax,bx)+.01,Math.max(az,bz)+.01,wy))continue;
    L.push([ax,wy+wh,az],[bx,wy+wh,bz]);q([ax,wy,az],[bx,wy,bz],[bx,wy+wh,bz],[ax,wy+wh,az],.72,.80,.92,.16)}
  var nw=o.length/7-nf;L.forEach(function(v){o.push(v[0],v[1],v[2],.86,.91,.98,.75)});
  mesh={nf:nf,nw:nw,nl:L.length};
  if(gl)gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(o),gl.STATIC_DRAW)}
/* ---- data of the area ---- */
function has(m){return m>>(players-1)&1}
function hp(h,c){return c>=4&&c<7?Math.floor(h*[1,1.25,1.375,1.5][players-1]):h}
function collect(){
  pts=[];
  if(!area){ // the whole stage: a number on each area
    Object.keys(AREAS).forEach(function(k){var a=AREAS[k];if(a.s!==stage)return;var q=a.pts.concat(a.pl);if(!q.length)return;
      var s=[0,0,0];q.forEach(function(p){s[0]+=p[0];s[1]+=p[1];s[2]+=p[2]});
      pts.push({k:'area',x:s[0]/q.length,y:s[1]/q.length,z:s[2]/q.length,label:k,n:+k,list:[]})});return}
  var A=AREAS[area],n=0;
  A.pl.forEach(function(p){if(!has(p[7]))return;n++;pts.push({k:'pl',x:p[0],y:p[1],z:p[2],label:'',list:[[p[3],p[4],p[5],p[6]]]})});
  A.pts.forEach(function(p){var l=p[3].filter(function(g){return has(g[4])});if(l.length)pts.push({k:'sp',x:p[0],y:p[1],z:p[2],label:String(l.length),loop:l.some(function(g){return g[6]}),list:l})});
  var nr=A.near.filter(function(g){return has(g[4])});if(nr.length)pts.push({k:'near',list:nr});
  A.ex.forEach(function(e){pts.push({k:'ex',x:e[2],y:e[3],z:e[4],label:'',list:[]})});
  var w={boss:0,sp:1,mid:2,low:3};pts.sort(function(a,b){return(a.k==='ex')-(b.k==='ex')||w[kind(a)]-w[kind(b)]||(a.k==='pl')-(b.k==='pl')})}
function kind(p){var m=0;p.list.forEach(function(g){var c=g[3];m=Math.max(m,c>=7?2.5:c>=4?3:c==3?2:1)});return m==3?'boss':m==2.5?'sp':m==2?'mid':'low'}
function extent(){
  var M=MAPS[stage],b={x0:1e9,x1:-1e9,z0:1e9,z1:-1e9,y1:-1e9},i,f=M.f;
  function add(x,y,z,m){b.x0=Math.min(b.x0,x-m);b.x1=Math.max(b.x1,x+m);b.z0=Math.min(b.z0,z-m);b.z1=Math.max(b.z1,z+m);b.y1=Math.max(b.y1,y)}
  if(!area)for(i=0;i<f.length;i+=4)add(M.x0+f[i]+f[i+2]/2,f[i+3]/4,M.z0+f[i+1],f[i+2]/2+1);
  else{var A=AREAS[area];A.pts.concat(A.pl).forEach(function(p){add(p[0],p[1]+2,p[2],9)});A.ex.forEach(function(e){add(e[2],e[3]+2,e[4],6)})}
  b.x0=Math.floor(b.x0);b.z0=Math.floor(b.z0);b.x1=Math.ceil(b.x1);b.z1=Math.ceil(b.z1);return b}
/* ---- camera ---- */
function reset(){var b=box,s=size(),w=b.x1-b.x0,h=b.z1-b.z0;
  cam={x:(b.x0+b.x1)/2,y:0,z:(b.z0+b.z1)/2,yaw:mode==='3d'?.5:0,pitch:mode==='3d'?.85:Math.PI/2,
    half:Math.max(h/2,w/2*s[1]/s[0])*1.06};
  var ys=pts.filter(function(p){return p.y!==undefined}).map(function(p){return p.y});cam.y=ys.length?ys.reduce(function(a,c){return a+c})/ys.length:0;draw()}
function size(){var r=tc.getBoundingClientRect();return[r.width||1,r.height||1]}
function matrix(){ // orthographic for 2D, perspective for 3D
  var s=size(),as=s[0]/s[1],cy=Math.cos(cam.yaw),sy=Math.sin(cam.yaw),cp=Math.cos(cam.pitch),sp=Math.sin(cam.pitch);
  var R=[cy,0,-sy],U=[-sy*sp,cp,-cy*sp],B=[sy*cp,sp,cy*cp],T0=[cam.x,cam.y,cam.z];
  function d(a){return -(a[0]*T0[0]+a[1]*T0[1]+a[2]*T0[2])}
  var h=cam.half,far=500,near,D,m;
  if(mode==='2d'){near=-400;far=400;
    m=function(x,y,z){return[x/(h*as),y/h,-z*2/(far-near)-(far+near)/(far-near),1]};D=0}
  else{D=h/.36;near=Math.max(.5,D*.05);far=D*6+200;m=null}
  var V=[R[0],U[0],B[0],0,R[1],U[1],B[1],0,R[2],U[2],B[2],0,d(R),d(U),d(B)-D,1],P;
  if(m)P=[1/(h*as),0,0,0,0,1/h,0,0,0,0,-2/(far-near),0,0,0,-(far+near)/(far-near),1];
  else{var k=1/.36;P=[k/as,0,0,0,0,k,0,0,0,0,(far+near)/(near-far),-1,0,0,2*far*near/(near-far),0]}
  var o=new Float32Array(16),i,j,l;for(i=0;i<4;i++)for(j=0;j<4;j++){var q=0;for(l=0;l<4;l++)q+=P[l*4+j]*V[i*4+l];o[i*4+j]=q}
  return o}
var raf=0;function draw(){if(!raf)raf=requestAnimationFrame(paint)}
function paint(){raf=0;
  var s=size(),dp=Math.min(window.devicePixelRatio||1,2),W=Math.round(s[0]*dp),H=Math.round(s[1]*dp),m=matrix();
  [gc,tc].forEach(function(c){if(c.width!==W||c.height!==H){c.width=W;c.height=H}});
  if(gl&&mesh){gl.viewport(0,0,W,H);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);gl.uniformMatrix4fv(uM,false,m);
    gl.depthMask(true);gl.drawArrays(gl.TRIANGLES,0,mesh.nf);gl.depthMask(false);gl.drawArrays(gl.TRIANGLES,mesh.nf,mesh.nw);gl.drawArrays(gl.LINES,mesh.nf+mesh.nw,mesh.nl);gl.depthMask(true)}
  g2.setTransform(dp,0,0,dp,0,0);g2.clearRect(0,0,s[0],s[1]);
  if(!gl){g2.fillStyle='#fff';g2.font='15px sans-serif';g2.fillText(T('地形の表示には WebGL が必要です。','The ground needs WebGL.'),16,28)}
  pts.forEach(function(p){if(p.x===undefined){p.sx=-99;return}
    var x=p.x,y=p.y,z=p.z,w=m[3]*x+m[7]*y+m[11]*z+m[15];if(w<=0){p.sx=-99;return}
    p.sx=((m[0]*x+m[4]*y+m[8]*z+m[12])/w*.5+.5)*s[0];p.sy=(.5-(m[1]*x+m[5]*y+m[9]*z+m[13])/w*.5)*s[1];p.d=w>1?w:(m[2]*x+m[6]*y+m[10]*z+m[14])});
  pts.map(function(p,i){return[p,i]}).filter(function(a){return a[0].sx>-50}).sort(function(a,b){return(a[1]===sel)-(b[1]===sel)||b[0].d-a[0].d}).forEach(function(a){
    var p=a[0],on=a[1]===sel,r=p.k==='area'?16:p.k==='sp'?12:p.k==='ex'?9:7;if(on)r+=3;
    g2.beginPath();
    if(p.k==='ex'){g2.moveTo(p.sx,p.sy-r);g2.lineTo(p.sx+r,p.sy+r*.8);g2.lineTo(p.sx-r,p.sy+r*.8);g2.closePath();g2.fillStyle=COL.ex}
    else{g2.arc(p.sx,p.sy,r,0,7);g2.fillStyle=p.k==='area'?'#fff':COL[kind(p)]}
    g2.fill();g2.lineWidth=on?3:2;g2.strokeStyle=on?'#fff':'#11151c';g2.stroke();
    if(p.label){g2.fillStyle=p.k==='sp'&&kind(p)==='boss'?'#fff':'#11151c';g2.font='700 13px "Segoe UI",sans-serif';g2.textAlign='center';g2.textBaseline='middle';g2.fillText(p.label,p.sx,p.sy+.5)}})}
/* ---- the page ---- */
function seg(el,opts,cur,fn){el.innerHTML='';opts.forEach(function(o){var b=document.createElement('button');b.type='button';b.textContent=o[1];b.setAttribute('aria-pressed',o[0]===cur);b.onclick=function(){fn(o[0])};el.appendChild(b)})}
function ids(s){return Object.keys(AREAS).filter(function(k){return AREAS[k].s===s})}
function ui(){
  $('st').innerHTML=order.map(function(s){return'<option value="'+s+'"'+(s===stage?' selected':'')+'>'+stageName(s)+'</option>'}).join('');
  $('ar').innerHTML='<option value="0">'+T('ステージ全体','Whole stage')+'</option>'+ids(stage).map(function(k){return'<option value="'+k+'"'+(+k===area?' selected':'')+'>'+k+'</option>'}).join('');
  seg($('pl'),[1,2,3,4].map(function(n){return[n,n===4?'4+':String(n)]}),players,function(v){players=v;sel=-1;collect();ui();draw()});
  seg($('vw'),[['2d','2D'],['3d','3D']],mode,function(v){mode=v;ui();reset()});
  $('lg').innerHTML=area?['low','mid','boss','sp'].map(function(c){return'<span><i style="background:'+COL[c]+'"></i>'+clsName(c)+'</span>'}).join('')+'<span>'+T('大きい丸：続けて出てくる場所（数字は数）','Large: enemies keep coming from here (number of them)')+'</span><span>'+T('小さい丸：ここに1体','Small: one enemy stands here')+'</span><span><i style="background:'+COL.ex+';border-radius:0;clip-path:polygon(50% 0,100% 100%,0 100%)"></i>'+T('出口','Exit')+'</span>':'<span>'+T('番号はエリアです。押すと開きます。','The numbers are areas. Press one to open it.')+'</span>';
  $('how').textContent=mode==='2d'?T('ドラッグで動かす、ホイールか2本指で拡大。明るい床ほど高い場所です。','Drag to move; wheel or two fingers to zoom. Lighter floors are higher.'):T('ドラッグで回す、右ドラッグか2本指で動かす、ホイールか2本指で拡大。','Drag to turn; right-drag or two fingers to move; wheel or two fingers to zoom.');
  tc.setAttribute('aria-label',stageName(stage)+(area?' '+T('エリア','Area')+' '+area:''));
  var h='';
  if(!area)ids(stage).forEach(function(k){h+='<div class="pt"><button type="button" data-a="'+k+'">'+T('エリア ','Area ')+k+'<span class="c">'+AREAS[k].n[players-1]+T(' 体',' enemies')+'</span></button></div>'});
  else{var n=0;pts.forEach(function(p,i){if(p.k==='ex')return;if(p.k==='sp')n++;
    var t=p.k==='near'?T('プレイヤーの近く','Near a player'):p.k==='pl'?esc(p.list[0][1]):T('出現場所 ','Spawn point ')+n;
    h+='<div class="pt'+(i===sel?' on':'')+'" data-i="'+i+'"><button type="button" aria-expanded="'+(i===sel)+'"><span class="tag '+kind(p)+'">'+clsName(kind(p))+'</span>'+t+'<span class="c">'+(p.k==='pl'?'HP '+hp(p.list[0][2],p.list[0][3]):p.list.length+T(' 体','')+(p.loop?' ∞':''))+'</span></button>';
    if(i===sel)h+='<ul>'+p.list.map(function(g){var c=cls(g[3]),t2=('0'+g[0].toString(16).toUpperCase()).slice(-2);return'<li><span class="tag '+c+'">'+clsName(c)+'</span><a href="data.html#t'+t2+'">'+esc(g[1])+'</a><span class="hp">HP '+hp(g[2],g[3])+'</span></li>'}).join('')+'</ul>';
    h+='</div>'})}
  $('ls').innerHTML=h||'<p class="hint" style="padding:12px;margin:0">'+T('このエリアに敵は出ません。','No enemies here.')+'</p>';
  $('nx').innerHTML=area?T('敵の合計：','Enemies in all: ')+AREAS[area].n[players-1]+(AREAS[area].next.length?'<br>'+T('次のエリア：','Next area: ')+AREAS[area].next.map(function(k){return AREAS[k]?'<a href="#a'+k+'">'+k+'</a>':k}).join(', '):''):''}
function pick(i,scroll){sel=i===sel?-1:i;ui();draw();if(scroll&&sel>=0){var e=$('ls').querySelector('.on'),l=$('ls');if(e&&l.scrollHeight>l.clientHeight)l.scrollTop=e.offsetTop-l.offsetTop-40}}
function go(s,a,nohash){stage=s;area=a;sel=-1;collect();box=extent();build();ui();reset();if(!nohash)history.replaceState(null,'',a?'#a'+a:'#s'+s)}
$('ls').addEventListener('click',function(e){var b=e.target.closest('button');if(!b)return;if(b.dataset.a)go(stage,+b.dataset.a);else pick(+b.parentNode.dataset.i)});
$('st').onchange=function(){go(+this.value,0)};
$('ar').onchange=function(){go(stage,+this.value)};
function zoom(k){cam.half=Math.min(300,Math.max(3,cam.half*k));draw()}
$('zi').onclick=function(){zoom(.77)};$('zo').onclick=function(){zoom(1.3)};$('zr').onclick=reset;
function pan(dx,dy){var k=2*cam.half/size()[1],c=Math.cos(cam.yaw),s=Math.sin(cam.yaw),v=dy*k/Math.max(.35,Math.sin(cam.pitch));dx*=k;cam.x-=dx*c+v*s;cam.z-=v*c-dx*s;draw()}
var P={},moved=0,gap=0;
tc.addEventListener('contextmenu',function(e){e.preventDefault()});
tc.addEventListener('pointerdown',function(e){tc.setPointerCapture(e.pointerId);P[e.pointerId]=[e.clientX,e.clientY];moved=0;gap=0});
tc.addEventListener('pointermove',function(e){var p=P[e.pointerId];if(!p)return;var dx=e.clientX-p[0],dy=e.clientY-p[1],k=Object.keys(P);P[e.pointerId]=[e.clientX,e.clientY];moved+=Math.abs(dx)+Math.abs(dy);
  if(k.length>1){var a=P[k[0]],b=P[k[1]],d=Math.hypot(a[0]-b[0],a[1]-b[1]);if(gap)zoom(gap/d);gap=d;pan(dx/2,dy/2)}
  else if(mode==='2d'||e.buttons&2||e.shiftKey)pan(dx,dy);
  else{cam.yaw-=dx*.007;cam.pitch=Math.min(1.5,Math.max(.15,cam.pitch+dy*.006));draw()}});
function up(e){if(!P[e.pointerId])return;delete P[e.pointerId];gap=0;if(e.type==='pointerup'&&moved<6){var r=tc.getBoundingClientRect(),x=e.clientX-r.left,y=e.clientY-r.top,b=-1,bd=22;
  pts.forEach(function(p,i){var d=Math.hypot(p.sx-x,p.sy-y);if(d<bd&&p.k!=='ex'){bd=d;b=i}});if(b>=0){if(pts[b].k==='area')go(stage,pts[b].n);else if(b!==sel)pick(b,true)}}}
tc.addEventListener('pointerup',up);tc.addEventListener('pointercancel',up);
tc.addEventListener('wheel',function(e){e.preventDefault();zoom(Math.exp(Math.max(-60,Math.min(60,e.deltaY))*.003))},{passive:false});
new ResizeObserver(draw).observe(tc);
addEventListener('lang',ui);
function hash(){var m=/^#([as])(\d+)$/.exec(location.hash);if(m&&m[1]==='a'&&AREAS[m[2]])go(AREAS[m[2]].s,+m[2],true);else if(m&&m[1]==='s'&&STAGE[m[2]])go(+m[2],0,true);else go(3,1,true)}
addEventListener('hashchange',hash);hash();
})();
