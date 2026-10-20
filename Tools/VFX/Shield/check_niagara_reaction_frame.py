"""Seek actual Niagara simulation time, not just a MID time override."""
import unreal
def frame(material_path,component_path,age,mode=0):
 age=float(age);mode=int(mode)
 mid=unreal.find_object(None,material_path);component=unreal.find_object(None,component_path)
 assert mid and component
 mid.set_vector_parameter_value('ShieldHitDirection',unreal.LinearColor(-.5,.866,0,1))
 mid.set_scalar_parameter_value('ShieldAge',age)
 mid.set_scalar_parameter_value('ShieldMode',mode)
 component.reinitialize_system()
 component.advance_simulation(max(1,round(age*120)),1/120)
 print('Actual Niagara simulation advanced to %.3f s, mode %d'%(age,mode))
