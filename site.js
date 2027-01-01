// language switch: html[data-lang] shows one of data-ja / data-en
(function(){
  var h=document.documentElement,s=null;
  try{s=localStorage.getItem('lang')}catch(e){}
  var q=/[?&]lang=(ja|en)/.exec(location.search);
  function set(l){h.lang=l;h.dataset.lang=l;var t=document.querySelector('meta[name="title-'+l+'"]');if(t)document.title=t.content;window.dispatchEvent(new Event('lang'))}
  set(q?q[1]:(s==='ja'||s==='en')?s:/^ja/i.test(navigator.language||'')?'ja':'en');
  window.T=function(ja,en){return h.dataset.lang==='ja'?ja:en};
  document.addEventListener('DOMContentLoaded',function(){
    set(h.dataset.lang);
    document.querySelectorAll('.lang').forEach(function(b){b.addEventListener('click',function(){
      var l=h.dataset.lang==='ja'?'en':'ja';try{localStorage.setItem('lang',l)}catch(e){}set(l)})});
    if(matchMedia('(prefers-reduced-motion:reduce)').matches)document.querySelectorAll('video').forEach(function(v){v.removeAttribute('autoplay');v.pause();v.controls=true});
  });
})();
window.STAGE={3:['ディーゼルタウン','Diesel Town'],4:['ロイズモール','Roy\'s Mall'],5:['オペラ','Opera'],6:['シップヤード','Shipyard'],7:['プロローグ','Prologue']};
window.stageName=function(s){return T(STAGE[s][0],STAGE[s][1])};
window.cls=function(c){return c>=7?'sp':c>=4?'boss':c==3?'mid':'low'};
window.clsName=function(c){return {sp:T('特別','Special'),boss:T('ボス','Boss'),mid:T('強','Strong'),low:T('ザコ','Grunt')}[c]};
