module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    implicit none
    real(dp), parameter :: PI = 3.141592653589793238462643383279502884_dp
  contains
    function Fstring(x,t,L,c,x0,h,n,d,p_exp) bind(c, name="Fstring") result(res)
        real(c_double), intent(in), value :: x,t,L,c,x0,h,d,p_exp
        integer(c_int), intent(in), value :: n
        real(c_double) :: res

        integer :: u
        real(dp) :: A, omega, dn

        res = 0.0_c_double
        do u = 1, n
            A = (2.0_dp * h * L**2) / (PI**2 * u**2 * x0 * (L - x0)) * sin(PI * u * x0 / L)
            omega = u * PI * c / L
            dn = d * real(u, dp)**p_exp
            res = res + A * sin(u * PI * x / L) * cos(omega * t) * exp(-dn * t)
        end do
    end function Fstring
end module string
