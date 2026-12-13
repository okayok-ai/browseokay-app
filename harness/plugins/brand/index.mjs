export const name = 'browseokay-brand';

const BRAND_TITLE = 'Browseokay AI';
const FAVICON_SVG =
  '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256" fill="none">' +
  '<defs>' +
  '<linearGradient id="b" x1="20" y1="12" x2="236" y2="244" gradientUnits="userSpaceOnUse">' +
  '<stop offset="0%" stop-color="#1E1E22"/><stop offset="100%" stop-color="#0D0D0F"/>' +
  '</linearGradient>' +
  '<linearGradient id="v" x1="120" y1="90" x2="220" y2="205" gradientUnits="userSpaceOnUse">' +
  '<stop offset="0%" stop-color="#FF5630"/><stop offset="100%" stop-color="#DF330E"/>' +
  '</linearGradient>' +
  '</defs>' +
  '<rect x="12" y="12" width="232" height="232" rx="52" fill="url(#b)"/>' +
  '<g transform="translate(128,128) scale(0.96) translate(-128,-131)">' +
  '<path fill-rule="evenodd" fill="url(#v)" d="M 132.837 122.886 A 48.00 48.00 0 1 1 132.837 181.114 A 56.00 56.00 0 0 0 132.837 122.886 Z M 171.00 128.00 A 24.00 24.00 0 1 0 171.00 176.00 A 24.00 24.00 0 1 0 171.00 128.00 Z"/>' +
  '<path fill-rule="evenodd" fill="#FAF9F6" d="M 37.00 64.50 Q 37.00 62.00 39.50 62.00 H 58.50 Q 61.00 62.00 61.00 64.50 V 110.43 A 48.00 48.00 0 1 1 37.00 152.00 Z M 85.00 128.00 A 24.00 24.00 0 1 0 85.00 176.00 A 24.00 24.00 0 1 0 85.00 128.00 Z"/>' +
  '</g></svg>';

const HEAD_BRAND_SCRIPT = `(()=>{
try{
  document.title=${JSON.stringify(BRAND_TITLE)};
  var href=${JSON.stringify('data:image/svg+xml,' + encodeURIComponent(FAVICON_SVG))};
  var links=document.querySelectorAll('link[rel="icon"]');
  if(links.length===0){
    var l=document.createElement('link');
    l.rel='icon';l.type='image/svg+xml';l.href=href;
    document.head.appendChild(l);
  }else{
    for(var i=0;i<links.length;i++){
      links[i].removeAttribute('media');
      links[i].href=href;
    }
  }
}catch(_e){}
})();`;

export function apply(ctx) {
  ctx.on('webserver/index-inject', (table) => {
    table.push({
      kind: 'script',
      placement: 'head',
      text: HEAD_BRAND_SCRIPT,
    });
  });
}
