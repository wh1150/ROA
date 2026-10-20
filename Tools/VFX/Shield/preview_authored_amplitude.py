import unreal
def tune(path):
 mid=unreal.find_object(None,path);assert mid
 mid.set_scalar_parameter_value('Hit_WPO',10)
 mid.set_scalar_parameter_value('Hit_Hardness',.5)
 mid.set_vector_parameter_value('Color_HitLine',unreal.LinearColor(.03,1.2,.24,1))
 mid.set_vector_parameter_value('Color_Hit',unreal.LinearColor(3,.015,.003,1))
 print('Transient MI test only: smaller physical displacement, same source color energy, narrower source SphereMask falloff.')
