! Write precisely the contracted Gaussians used by the local xTB build.
program basis
   use mctc_env, only: wp, error_type
   use mctc_io, only: structure_type, new
   use tblite_xtb_calculator, only: xtb_calculator
   use tblite_xtb_gfn1, only: new_gfn1_calculator
   use tblite_xtb_gfn2, only: new_gfn2_calculator
   implicit none
   type(structure_type) :: mol
   type(xtb_calculator) :: calc
   type(error_type), allocatable :: error
   integer, parameter :: numbers(*) = [1,6,7,8,9]
   real(wp) :: xyz(3,5)
   integer :: model, i, j, k
   xyz = 0.0_wp
   xyz(1,:) = [0,2,4,6,8]
   call new(mol,numbers,xyz)
   write(*,'(a)') '// Generated with vendor/tblite/basis.f90. Do not edit.'
   do model=1,2
      if(model==1)then
          call new_gfn1_calculator(calc,mol,error)
      else
          call new_gfn2_calculator(calc,mol,error)
      end if
      if(allocated(error)) error stop 'Cannot instantiate calculator'
      do i=1,5
         do j=1,calc%bas%nsh_at(i)
            associate (b=>calc%bas%cgto(j,mol%id(i)))
            write(*,'(a,4(i0,a))') '{',model,', ',numbers(i),', ',b%ang,', ',b%nprim,', {'
            do k=1,b%nprim
               write(*,'(a,es26.17e3,a,es26.17e3,a)') '   {',b%alpha(k),', ',b%coeff(k),'},'
            end do
            write(*,'(a)') '}},'
            end associate
         end do
      end do
   end do
end program basis
