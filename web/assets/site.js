"use strict";
const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
function activate(tab) {
  tabs.forEach(t => { const selected=t===tab; t.setAttribute("aria-selected",String(selected)); t.tabIndex=selected?0:-1; document.getElementById(t.getAttribute("aria-controls")).hidden=!selected; });
}
tabs.forEach((tab,i) => { tab.addEventListener("click",()=>activate(tab)); tab.addEventListener("keydown",event=>{let next;if(event.key==="ArrowRight")next=(i+1)%tabs.length;else if(event.key==="ArrowLeft")next=(i+tabs.length-1)%tabs.length;else if(event.key==="Home")next=0;else if(event.key==="End")next=tabs.length-1;if(next!==undefined){event.preventDefault();activate(tabs[next]);tabs[next].focus();}}); });
const button=document.getElementById("download-iso");
fetch("releases.json",{cache:"no-store"}).then(response=>{if(!response.ok)throw Error("release");return response.json();}).then(release=>{
  if(!/^\d+\.\d+\.\d+$/.test(release.version)||!release.iso||!/^[a-f0-9]{64}$/.test(release.iso.sha256))throw Error("format");
  const url=new URL(release.iso.url,document.baseURI);
  const base=new URL("./",document.baseURI);
  if(url.origin!==base.origin||!url.pathname.startsWith(base.pathname+"releases/"))throw Error("url");
  button.href=url.href;button.removeAttribute("aria-disabled");button.removeAttribute("tabindex");button.setAttribute("download","");
  document.getElementById("release-status").textContent="EnoaOS "+release.version+" · vývojové sestavení · "+(release.iso.size/1048576).toFixed(1)+" MB";
  document.getElementById("iso-hash").textContent=release.iso.sha256;
  const copy=document.getElementById("copy-hash");copy.disabled=false;
  copy.addEventListener("click",async()=>{try{await navigator.clipboard.writeText(release.iso.sha256);document.getElementById("copy-status").textContent="Zkopírováno.";}catch{document.getElementById("copy-status").textContent="Označ a zkopíruj součet ručně.";}}); 
}).catch(()=>{document.getElementById("release-status").textContent="Balík zatím není dostupný na tomto serveru. ISO najdeš také v GitHub Actions.";button.textContent="Sestavení na GitHubu";button.href="https://github.com/Paulie057/EnoaOS/actions";button.removeAttribute("aria-disabled");button.removeAttribute("tabindex");});
