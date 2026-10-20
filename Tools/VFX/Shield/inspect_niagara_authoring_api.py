import unreal
for name in ('FXConverterUtilitiesLibrary','NiagaraScriptConversionContext','NiagaraEmitterConversionContext','NiagaraSystemConversionContext'):
 cls=getattr(unreal,name,None)
 print(name,cls,[x for x in dir(cls) if any(s in x for s in ('context','module','input','parameter','emitter','finalize'))] if cls else '')
