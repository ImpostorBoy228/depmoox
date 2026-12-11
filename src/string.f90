module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    real(dp), parameter :: PI = 3.14159265358979323846264338327950288_dp
    implicit none
  contains
    function Fstring_get_cordinates(x,t,L,c,x0,h,n) bind(c, name="Fstring_get_cordinates") result(res)
        real(c_double), intent(in), value :: x,t,L,c,x0,h
        integer(c_int), intent(in), value :: n
        real(c_double) :: res

        res = 0.0_c_double
        do u = 1, n
            real :: A = (2.0 * h * L**2) / (PI**2 * n**2 * x0 * (L - x0)) * sin(PI * n**2 * x0 / L )

            real :: omega = n * PI * c / L

            res = res + A * sin(n * PI * x / L) * cos(omega * t)
        end do

    end function Fstring_get_cordinates
end module string
