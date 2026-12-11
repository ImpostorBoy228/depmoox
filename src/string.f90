module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    implicit none
    real(dp), parameter :: PI = 3.14159265358979323846264338327950288_dp
  contains
    function Fstring_gety(x,t,L,c,x0,h,n) bind(c, name="Fstring_gety") result(res)
        real(c_double), intent(in), value :: x,t,L,c,x0,h
        integer(c_int), intent(in), value :: n
        real(c_double) :: res

        integer :: u
        real(dp) :: A, omega

        res = 0.0_c_double
        do u = 1, n
            A = (2.0_dp * h * L**2) / (PI**2 * u**2 * x0 * (L - x0)) * sin(PI * u * x0 / L)
            omega = u * PI * c / L
            res = res + A * sin(u * PI * x / L) * cos(omega * t)
        end do
    end function Fstring_gety

    function Fstring_gety_damped(x,t,L,c,x0,h,n,d) bind(c, name="Fstring_gety_damped") result(res)
        real(c_double), intent(in), value :: x,t,L,c,x0,h,d
        integer(c_int), intent(in), value :: n
        real(c_double) :: res

        res = Fstring_gety(x,t,L,c,x0,h,n) * exp(-d * t)
    end function Fstring_gety_damped
end module string
