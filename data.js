(function(){
'use strict';
var $=function(i){return document.getElementById(i)},st=0,ec='',open={};
function esc(s){return String(s).replace(/[&<>"]/g,function(c){return{'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]})}
function seg(el,opts,cur,fn){el.innerHTML='';opts.forEach(function(o){var b=document.createElement('button');b.type='button';b.textContent=o[1];b.setAttribute('aria-pressed',o[0]===cur);b.onclick=function(){fn(o[0])};el.appendChild(b)})}
var order=[7,3,4,6,5],SJ={'プロローグ':7,'Diesel_Town':3,"Roy's_Mall":4,'Opera':5,'Shipyard':6};
function bosses(a){var m={};function add(n,hp,c){if(c>=4&&c<7)(m[n]=m[n]||{})[hp]=1}
  a.pl.forEach(function(p){add(p[4],p[5],p[6])});a.near.forEach(function(g){add(g[1],g[2],g[3])});a.pts.forEach(function(p){p[3].forEach(function(g){add(g[1],g[2],g[3])})});
  return Object.keys(m).map(function(n){return esc(n)+' <span class="hint">('+Object.keys(m[n]).join(' / ')+')</span>'}).join(', ')||'–'}
function areas(){
  seg($('ast'),[[0,T('全部','All')]].concat(order.map(function(s){return[s,stageName(s)]})),st,function(v){st=v;areas()});
  var h='<div class="tw"><table><thead><tr><th>'+T('ステージ','Stage')+'</th><th class="n">'+T('エリア','Area')+'</th>'+[1,2,3,4].map(function(n){return'<th class="n">'+T(n+'人',n+'P')+'</th>'}).join('')+'<th>'+T('ボス（1人のときのHP）','Bosses (HP for 1 player)')+'</th><th>'+T('次のエリア','Next')+'</th></tr></thead><tbody>';
  order.forEach(function(s){if(st&&st!==s)return;Object.keys(AREAS).forEach(function(k){var a=AREAS[k];if(a.s!==s)return;
    h+='<tr><td>'+stageName(s)+'</td><td class="n"><a href="map.html#a'+k+'">'+k+'</a></td>'+a.n.map(function(n){return'<td class="n">'+n+'</td>'}).join('')+'<td>'+bosses(a)+'</td><td>'+(a.next.map(function(n){return AREAS[n]?'<a href="map.html#a'+n+'">'+n+'</a>':n}).join(', ')||'–')+'</td></tr>'})});
  $('atab').innerHTML=h+'</tbody></table></div>'}
function enemies(){
  seg($('ec'),[['',T('全部','All')],['boss',clsName('boss')],['sp',clsName('sp')],['mid',clsName('mid')],['low',clsName('low')]],ec,function(v){ec=v;enemies()});
  var q=$('q').value.trim().toUpperCase(),n=0,h='';
  ENEMIES.forEach(function(k){
    if(ec&&k.c.indexOf(ec)<0)return;
    var names=k.n.map(function(x){return x[0]});
    if(q&&k.t!==q&&!names.some(function(x){return x.indexOf(q)>=0}))return;
    n++;var hp=[];k.n.forEach(function(x){hp=hp.concat(x[1])});hp=hp.filter(function(x){return x>0});var lo=Math.min.apply(0,hp),hi=Math.max.apply(0,hp);
    var c=['boss','sp','mid','low'].filter(function(x){return k.c.indexOf(x)>=0});
    var show=q?names.filter(function(x){return x.indexOf(q)>=0}):names;if(!show.length)show=names;
    h+='<details class="en" id="t'+k.t+'"'+(open[k.t]?' open':'')+'><summary><b>'+esc(show.slice(0,3).join(' / '))+(names.length>Math.min(3,show.length)?' <span class="hint">'+T('ほか '+(names.length-Math.min(3,show.length))+' 人','+'+(names.length-Math.min(3,show.length)))+'</span>':'')+'</b>'+c.map(function(x){return'<span class="tag '+x+'">'+clsName(x)+'</span>'}).join('')+'<span class="r">HP '+(lo===hi?lo:lo+'–'+hi)+'　'+T('種類 ','Kind ')+k.t+'</span></summary><div class="in"><p class="hint">'+k.st.map(function(s){return SJ[s]?stageName(SJ[s]):esc(s)}).join(T('、',', '))+(k.dmg?'　'+T('攻撃力 ','Attack power ')+esc(k.dmg):'')+'</p>'+
      k.mv.map(function(g){return g[1].length?'<div class="mv"><strong>'+g[0]+'</strong>'+g[1].map(function(m){return'<span>'+esc(m[0].replace(/離す\((\d+)f\)/g,T('離す($1f)','release ($1f)')).replace(/ , /g,T('、',', ')))+(m[1]?'<u>'+esc(m[1])+'</u>':'')+'</span>'}).join('')+'</div>':''}).join('')+
      '<div class="tw"><table><thead><tr><th>'+T('名前','Name')+'</th><th class="n">HP</th></tr></thead><tbody>'+k.n.map(function(x){return'<tr><td>'+esc(x[0])+'</td><td class="n">'+x[1].join(' / ')+'</td></tr>'}).join('')+'</tbody></table></div></div></details>'});
  $('cnt').textContent=n?T(n+' 種類',n+' kinds'):T('見つかりません。名前は英字で入れてください。','Nothing found. Names are in capital letters, as in the game.');
  $('elist').innerHTML=h;
  $('elist').querySelectorAll('details').forEach(function(d){d.addEventListener('toggle',function(){open[d.id.slice(1)]=d.open})})}
function all(){areas();enemies()}
$('q').addEventListener('input',enemies);addEventListener('lang',all);all();
function hash(){var m=/^#t([0-9A-F]{2})$/.exec(location.hash);if(m&&$('t'+m[1])){$('t'+m[1]).open=true;$('t'+m[1]).scrollIntoView()}}
addEventListener('hashchange',hash);hash();
})();
