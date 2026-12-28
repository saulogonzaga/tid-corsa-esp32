// Pagina de configuracao aberta no celular (gravada na flash).
#pragma once
static const char PAGINA[] = R"HTML(<!DOCTYPE html><html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>TID Corsa</title><style>
body{font:16px/1.5 system-ui,sans-serif;margin:0 auto;padding:16px;max-width:520px;background:#101418;color:#eef}
h1{font-size:22px}h2{font-size:17px;margin:28px 0 8px}
label{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:6px 0;border-bottom:1px solid #2a323a}
input{font:inherit;width:9em;padding:8px;border-radius:6px;border:1px solid #55606a;background:#1a2027;color:#fff}
input[type=checkbox]{width:24px;height:24px}input[type=file]{width:100%}
button{font:inherit;font-weight:600;width:100%;padding:12px;margin:12px 0;border:0;border-radius:8px;background:#ffb31a;color:#111}
#v{font-size:18px}#m{position:sticky;top:0;background:#1d5c3a;padding:8px;border-radius:6px;display:none}
</style></head><body><h1>TID Corsa</h1><div id="m"></div><p id="v">Lendo...</p>
<button id="h">Acertar relógio pelo celular</button>
<form id="f"><h2>Ajustes</h2><div id="c"></div>
<h2>Manutenção</h2><p>Confira os prazos no manual do carro. Zero desliga.</p><div id="t"></div>
<button>Salvar</button></form>
<h2>Atualizar o programa</h2><input type="file" id="a" accept=".bin"><button id="u">Enviar arquivo .bin</button>
<script>
const $=i=>document.getElementById(i);
const C=[['brilhoDia','Brilho de dia (%)',10,100],['brilhoNoite','Brilho à noite (%)',5,100],['bip','Bip',0,1,1],
['trocaSensores','Inverter sensores',0,1,1],['ajusteInt','Ajuste dentro (décimos de °C)',-100,100],['ajusteExt','Ajuste fora (décimos de °C)',-100,100],
['ajusteTensao','Ajuste da tensão (1000 = nenhum)',800,1200],['pulsosKm','Pulsos por km (0 = sem sinal)',0,60000],
['avisoVel','Aviso de velocidade (km/h)',0,180],['descansoMin','Descanso após (min)',0,480]];
const M=['Óleo do motor','Correia dentada','Calibrar pneus'];
M.forEach((n,i)=>C.push(['dias'+i,n+': dias',0,3650,0,1],['km'+i,n+': km',0,65000,0,1]));
for(const [k,n,a,b,x,t] of C){const l=document.createElement('label');l.textContent=n;const e=document.createElement('input');
e.id=e.name=k;if(x)e.type='checkbox';else{e.type='number';e.min=a;e.max=b;e.required=true}l.append(e);$(t?'t':'c').append(l)}
let z;const msg=t=>{$('m').textContent=t;$('m').style.display='block';clearTimeout(z);z=setTimeout(()=>$('m').style.display='none',5000)};
const envia=(u,d)=>fetch(u,{method:'POST',body:new URLSearchParams(d)}).then(async r=>{msg(await r.text())}).catch(()=>msg('Sem resposta do TID'));
async function le(p){try{const j=await(await fetch('/dados')).json();
$('v').textContent=`${j.hora} | ${j.volts} V | dentro ${j.dentro} °C | fora ${j.fora} °C`;
if(p)for(const [k,,,,x] of C)x?$(k).checked=!!j[k]:$(k).value=j[k]}catch(e){$('v').textContent='Sem resposta do TID'}}
$('h').onclick=()=>{const d=new Date();envia('/hora',{ano:d.getFullYear(),mes:d.getMonth()+1,dia:d.getDate(),hora:d.getHours(),min:d.getMinutes(),seg:d.getSeconds()})};
$('f').onsubmit=e=>{e.preventDefault();const d={};for(const [k,,,,x] of C)d[k]=x?+$(k).checked:$(k).value;envia('/ajustes',d)};
$('u').onclick=()=>{const a=$('a').files[0];if(!a)return msg('Escolha o arquivo primeiro');const d=new FormData();d.append('p',a);
msg('Enviando, não desligue o carro...');clearTimeout(z);fetch('/programa',{method:'POST',body:d}).then(async r=>msg(await r.text())).catch(()=>msg('Falhou'))};
le(1);setInterval(le,2000);
</script></body></html>)HTML";
