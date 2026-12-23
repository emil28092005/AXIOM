"""Optional independent implementation check. Requires CoolProp 8.1.0."""
from CoolProp import CoolProp as C
from eos import liquid
from run import CONDITIONS

def main():
    medium = C.AbstractState('HEOS','ParaHydrogen')
    medium.specify_phase(C.iphase_liquid)
    for name,t,p in CONDITIONS:
        row=liquid(t,p)
        medium.update(C.PT_INPUTS,p*1.e6,t)
        ref=dict(rho_kg_m3=medium.rhomass(), K_T_MPa=1.e-6/medium.isothermal_compressibility(),
                 cp_kJ_kg_K=medium.cpmass()/1000, cv_kJ_kg_K=medium.cvmass()/1000,
                 sound_m_s=medium.speed_sound())
        err=max(abs(row[k]/x-1) for k,x in ref.items())
        print(name, 'maximum relative error', err)
        if err>1.e-9:
            raise ValueError('Different equation or implementation')


if __name__=='__main__':
    main()
