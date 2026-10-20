"""Set a frozen PIE preview frame using paths returned by ActiveVisuals."""
import unreal
def frame(material_path,component_path,age,mode=0):
    age=float(age);mode=int(mode)
    mid=unreal.find_object(None,material_path)
    component=unreal.find_object(None,component_path)
    assert mid and component
    mid.set_vector_parameter_value('ShieldHitDirection',unreal.LinearColor(-.5,.866,0,1))
    for name,value in {'ShieldAge':age,'ShieldMode':mode}.items():
        mid.set_scalar_parameter_value(name,value)
    component.advance_simulation(3,.016)
    print('Frozen reaction frame: mode=%d age=%.3f'%(mode,age))
