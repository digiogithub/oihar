# /// script
# requires-python = ">=3.12"
# dependencies = ["sentence-transformers", "torch"]
# ///
"""Which technique finds the right memory: 50 invented memories, 50 questions, Spanish and English mixed.

    uv run spikes/memory/recall.py

Development only. It downloads the models and runs them on the processor. Results: docs/adr/0004-quick-memory.md
"""
import math
import re
import time
import unicodedata

M="""El wifi de invitados se llama Brezo y la clave está en la nevera
Mi hermana Nuria cumple años el 14 de marzo
Cojo el autobús los viernes
I am allergic to walnuts
The garden agent deploys on Tuesday mornings
El coche pasa la ITV en septiembre
Prefiero que las respuestas sean cortas
My dentist is Doctor Salas, on Elm Street
La reunión de presupuesto es el primer lunes de cada mes
Our cat is called Pixel and takes a pill every night
La caldera se reinicia manteniendo pulsado el botón azul diez segundos
I parked the car on level three, row F
Dejé las llaves de repuesto en casa de Tomás
The backup disk is the silver one in the second drawer
El proyecto Faro se entrega el 20 de junio
Use the staging server for tests, never the main one
A Marta no le gusta el cilantro
I want to read The Left Hand of Darkness
El fontanero se llama Andrés y cobra 40 euros la hora
My shoe size is 43
La contraseña del trastero la tiene el portero
Water the ferns every ten days
Estoy aprendiendo a tocar el ukelele
The brik project uses Postgres 17
En invierno apago la calefacción a las once
My flight to Lisbon leaves on the 9th at seven in the morning
El colegio de Leo cierra a las cuatro y media
Call the insurance company about the kitchen leak
El editor que uso es Helix con tema claro
I drink coffee without sugar
El informe trimestral lo revisa Carmen antes de enviarlo
The bike lock code is written inside the blue notebook
Los jueves ceno con mis padres
My monitor is connected through the dock, not directly
Tengo que renovar el carné de conducir en noviembre
Leo is afraid of dogs
La impresora solo funciona con el cable
The landlord prefers email to phone calls
Compré la lavadora en abril y tiene tres años de garantía
Friday afternoon is for reviewing pull requests
Mi equipo está en Murcia y en Oporto
I run five kilometres on Mondays and Wednesdays
El vecino de arriba ensaya con la batería los sábados
The demo for the client must be in English
No me gusta que me interrumpan antes de las diez
The router is behind the bookshelf
El vino que nos gustó se llamaba Peña Alta
My grandmother's recipe uses smoked paprika
La cita con el oculista es el 3 de febrero a las cinco
Keep the release notes under ten lines""".split("\n")
Q=[("cuándo es el cumpleaños de mi hermana",1),("qué red tienen que usar las visitas",0),("can I eat this nut cake",3),("puedo comer tarta de nueces",3),("qué día despliega el agente del jardín",4),("when does the car need its inspection",5),("dónde he aparcado",11),("where did I leave the spare keys",12),("quién tiene unas llaves de mi casa",12),("la calefacción no arranca, qué hago",10),("how do I reset the boiler",10),("qué disco es el de las copias de seguridad",13),("when is Faro due",14),("fecha límite de faro",14),("what should I not put in Marta's food",16),("qué libro quería leer",17),("how much does the plumber charge",18),("qué número calzo",19),("cada cuánto riego los helechos",21),("qué instrumento estoy aprendiendo",22),("qué base de datos usa brik",23),("a qué hora sale mi vuelo a Lisboa",25),("what time do I pick up Leo from school",26),("a quién tengo que llamar por la fuga de la cocina",27),("which text editor do I use",28),("cómo tomo el café",29),("who checks the quarterly report",30),("dónde está apuntado el código del candado",31),("am I free for dinner on Thursday",32),("por qué no se ve la pantalla",33),("when does my licence expire",34),("vamos a casa de un amigo que tiene un perro, pasa algo con Leo",35),("the printer does not respond over wifi",36),("cómo contacto con el casero",37),("is the washing machine still under warranty",38),("qué toca el viernes por la tarde",39),("where is my team",40),("qué días corro",41),("who makes that noise on Saturdays",42),("en qué idioma hago la demo",43),("can you call me at nine",44),("dónde está el router",45),("what was that wine we liked",46),("qué especia lleva la receta de mi abuela",47),("when do I see the eye doctor",48),("cómo de largas pueden ser las notas de la versión",49),("medicina del gato",9),("dentist address",7),("cuándo hablamos de presupuesto",8),("what is the plumber's name",18)]
NEG=["qué tiempo hace hoy","open the calculator","cuéntame un chiste","how many planets are there","sube el volumen","cuál es la capital de Francia","gracias, hasta luego","what is two hundred divided by eight","pon música tranquila","who painted the Mona Lisa"]
def toks(s):
    s=''.join(c for c in unicodedata.normalize('NFD',s.lower()) if not unicodedata.combining(c))
    stop=set("el la los las un una de del en a y que es se lo mi mis con por para no me qué cuando donde como quien cual the a an of in on is my i to for and it what when where how who does do did am are with at this that your you".split())
    return [w[:5] for w in re.findall(r'[a-z0-9]+',s) if w not in stop]
D=[toks(m) for m in M]; df={}
for d in D:
    for w in set(d): df[w]=df.get(w,0)+1
av=sum(map(len,D))/len(D)
def bm(q,docs=D):
    out=[]
    for d in docs:
        s=0
        for w in set(toks(q)):
            f=d.count(w)
            if f: s+=math.log(1+(len(docs)-df[w]+.5)/(df[w]+.5))*f*2.2/(f+1.2*(.25+.75*len(d)/av))
        out.append(s)
    return out
def rank(s): return sorted(range(len(s)),key=lambda i:-s[i])
def report(n,S):
    r=[rank(s).index(g) if max(s)>0 and s[g]>0 else 99 for s,(_,g) in zip(S,Q)]
    print(f"{n:28} top1 {sum(x<1 for x in r)}/{len(Q)} top3 {sum(x<3 for x in r)} top5 {sum(x<5 for x in r)}")
def fuse(a,b):
    ra,rb=rank(a),rank(b);s=[0]*len(a)
    for i,x in enumerate(ra):
        if a[x]>0:s[x]+=1/(60+i)
    for i,x in enumerate(rb): s[x]+=1/(60+i)
    return s
import torch; torch.set_num_threads(4)
from sentence_transformers import SentenceTransformer
B=[bm(q) for q,_ in Q]; report("lexical",B)
for name,dp,qp in [("intfloat/multilingual-e5-small","passage: ","query: "),("ibm-granite/granite-embedding-107m-multilingual","",""),("unsloth/embeddinggemma-300m","title: none | text: ","task: search result | query: "),("intfloat/multilingual-e5-base","passage: ","query: ")]:
    try:
        m=SentenceTransformer(name,device="cpu"); e=lambda x:m.encode(x,normalize_embeddings=True)
        d=e([dp+x for x in M]); ts=[];S=[]
        for q,_ in Q:
            t=time.time(); v=e([qp+q])[0]; ts.append(time.time()-t); S.append([float(x) for x in d@v])
        report(name[-28:],S); report("  + lexical RRF",[fuse(a,b) for a,b in zip(B,S)])
        report("  + lexical tiebreak 0.02",[[x+.02*min(l,5)/5*1 for x,l in zip(s,b)] for s,b in zip(S,B)])
        N=sorted(float(max(d@e([qp+q])[0])) for q in NEG); G=sorted(s[g] for s,(_,g) in zip(S,Q))
        print(f"   params {sum(p.numel() for p in m.parameters())/1e6:.0f}M dims {d.shape[1]} ms {sorted(ts)[25]*1000:.0f}; right min {G[0]:.2f} p10 {G[5]:.2f}; unrelated max {N[-1]:.2f}")
    except Exception as x: print(name,repr(x)[:300])
