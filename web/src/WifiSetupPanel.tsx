import {useEffect, useRef, useState, type FormEvent} from 'react';
import './wifi-setup.css';

type SerialLike = {
 open(options:{baudRate:number}):Promise<void>;
 close():Promise<void>;
 readable:ReadableStream<Uint8Array>|null;
 writable:WritableStream<Uint8Array>|null;
};
type SerialManagerLike = {requestPort():Promise<SerialLike>};
declare global { interface Navigator { serial?:SerialManagerLike } }

const wait=(ms:number)=>new Promise(resolve=>window.setTimeout(resolve,ms));
const hex=(value:string)=>Array.from(new TextEncoder().encode(value),b=>b.toString(16).padStart(2,'0')).join('');

export function WifiSetupPanel(){
 const [ssid,setSsid]=useState(''),[password,setPassword]=useState(''),[busy,setBusy]=useState(false),[message,setMessage]=useState(''),[log,setLog]=useState('');
 const portRef=useRef<SerialLike|null>(null),readerRef=useRef<ReadableStreamDefaultReader<Uint8Array>|null>(null);
 async function disconnect(){
  try{await readerRef.current?.cancel()}catch{}
  try{readerRef.current?.releaseLock()}catch{}
  readerRef.current=null;
  try{await portRef.current?.close()}catch{}
  portRef.current=null;
 }
 useEffect(()=>()=>{void disconnect()},[]);
 async function configure(event:FormEvent){
  event.preventDefault();setMessage('');setLog('');
  if(!navigator.serial){setMessage('Gumamit ng Chrome o Edge sa secure na website para makakonekta sa USB serial.');return}
  const encoder=new TextEncoder(),ssidBytes=encoder.encode(ssid),passBytes=encoder.encode(password);
  if(!ssidBytes.length||ssidBytes.length>32||passBytes.length>63||(passBytes.length>0&&passBytes.length<8)){setMessage('SSID: 1–32 bytes. Password: 8–63 bytes, o iwanang blangko para sa open Wi-Fi.');return}
  setBusy(true);
  try{
   const port=await navigator.serial.requestPort();portRef.current=port;await port.open({baudRate:115200});
   if(!port.readable||!port.writable)throw new Error('Hindi mabuksan ang serial stream.');
   const reader=port.readable.getReader();readerRef.current=reader;
   let buffer='';
   void (async()=>{try{while(true){const {value,done}=await reader.read();if(done)break;if(!value)continue;buffer+=new TextDecoder().decode(value);const lines=buffer.split(/\r?\n/);buffer=lines.pop()??'';for(const line of lines){if(!line)continue;setLog(previous=>(previous+'\n'+line).trim().slice(-1800));if(line.includes('WIFI_CONFIG_RECEIVED'))setMessage('Wi-Fi details sent to ESP32. Waiting for it to connect…');if(line.includes('Wi-Fi connected; credentials saved.'))setMessage('ESP32 connected to Wi-Fi and saved the credentials.');if(line.includes('Wi-Fi setup hotspot:'))setMessage('Hindi nakakonekta ang ESP32. Binuksan nito ang setup hotspot para subukan muli.')}}}catch{}})();
   await wait(1800);
   const writer=port.writable.getWriter();
   try{await writer.write(encoder.encode(`WIFI_CONFIG:${hex(ssid)}:${hex(password)}\n`))}finally{writer.releaseLock()}
   setMessage('Ipinadala ang Wi-Fi details. Panatilihing nakakabit ang ESP32 at hintayin ang resulta.');
  }catch(error){await disconnect();setMessage(error instanceof Error?error.message:'Hindi makakonekta sa ESP32.');setBusy(false)}
 }
 return <section className="panel setup wifi-setup"><h2>Set up terminal Wi-Fi</h2><p>Ikabit ang ESP32 sa computer gamit ang USB. Isasama ang Wi-Fi details diretso sa device; hindi ito ipapadala sa cloud.</p>
  <form onSubmit={configure}>
   <label>Wi-Fi name<input value={ssid} onChange={e=>setSsid(e.target.value)} autoComplete="username" required maxLength={32} disabled={busy}/></label>
   <label>Wi-Fi password<input type="password" value={password} onChange={e=>setPassword(e.target.value)} autoComplete="new-password" maxLength={63} disabled={busy}/></label>
   <div className="wifi-actions"><button className="primary" disabled={busy}>{busy?'Connecting to ESP32…':'Connect ESP32 over USB'}</button>{busy&&<button type="button" className="outline" onClick={()=>{void disconnect();setBusy(false);setMessage('USB connection closed.')}}>Disconnect</button>}</div>
  </form>
  <p className="wifi-note" role="status">{message||'Kailangang isara muna ang Arduino Serial Monitor para mabuksan ng browser ang COM port.'}</p>
  {log&&<details className="wifi-log"><summary>ESP32 serial messages</summary><pre>{log}</pre></details>}
 </section>;
}
