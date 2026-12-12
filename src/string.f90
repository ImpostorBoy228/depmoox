module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    implicit none
    real(dp), parameter :: PI = 3.141592653589793238462643383279502884_dp

    type, bind(c) :: StringParams
        real(c_double) :: L        ! string length (m)
        real(c_double) :: c        ! wave speed sqrt(T/mu) (m/s)
        real(c_double) :: x0       ! pluck position from bridge (m)
        real(c_double) :: h        ! initial pluck displacement (m)
        integer(c_int) :: n        ! number of vibration modes
        real(c_double) :: damping  ! per-mode decay rate (1/s)
        real(c_double) :: p_exp    ! damping exponent for mode dependence (dimensionless)
        real(c_double) :: x_pickup ! pickup/evaluation position from bridge (m)
    end type StringParams
contains
    ! Computes string displacement y(x_pickup, t) in meters-like units of h.
    function Fstring(t, p) bind(c, name="Fstring") result(res)
        real(c_double), intent(in), value :: t
        type(StringParams), intent(in) :: p
        real(c_double) :: res

        integer :: u
        real(dp) :: A, omega, dn

        res = 0.0_c_double
        do u = 1, p%n
            A = (2.0_dp * p%h * p%L**2) / (PI**2 * u**2 * p%x0 * (p%L - p%x0)) * sin(PI * u * p%x0 / p%L)
            omega = u * PI * p%c / p%L
            dn = p%damping * real(u, dp)**p%p_exp
            res = res + A * sin(u * PI * p%x_pickup / p%L) * cos(omega * t) * exp(-dn * t)
        end do
    end function Fstring
end module string
