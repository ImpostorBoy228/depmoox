module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    implicit none
    real(dp), parameter :: PI = 3.141592653589793238462643383279502884_dp
    integer, parameter :: MODES = 64

    type, bind(c) :: StringState
        integer(c_int) :: n ! number of active modes
        real(c_double) :: L ! string length (m)
        real(c_double) :: x_pickup ! pickup/evaluation position from bridge (m)
        real(c_double) :: q(MODES) ! modal displacements
        real(c_double) :: qdot(MODES) ! modal velocities
        real(c_double) :: omega(MODES) ! modal angular frequencies
        real(c_double) :: gamma(MODES) ! modal damping rates
    end type StringState
contains
    subroutine Fstring_pluck(s, c, x0, h, damping, p_exp) bind(c, name="Fstring_pluck")
        type(StringState), intent(inout) :: s
        real(c_double), intent(in), value :: c, x0, h, damping, p_exp
        integer :: i
        real(dp) :: A, w, g

        do i = 1, s%n
            A = (2.0_dp * h * s%L**2) / &
                (PI**2 * real(i,dp)**2 * x0 * (s%L - x0)) * &
                sin(PI * real(i,dp) * x0 / s%L)
            w = real(i,dp) * PI * c / s%L
            g = damping * real(i,dp)**p_exp
            s%q(i) = A
            s%qdot(i) = 0.0_dp
            s%omega(i) = w
            s%gamma(i) = g
        end do
    end subroutine

    subroutine Fstring_pluck_impulse(s, x_pluck, J) bind(c, name="Fstring_pluck_impulse")
        type(StringState), intent(inout) :: s
        real(c_double), intent(in), value :: x_pluck, J
        integer :: i

        do i = 1, s%n
            s%qdot(i) = s%qdot(i) + &
                (2.0_dp * J / s%L) * sin(real(i,dp) * PI * x_pluck / s%L)
        end do
    end subroutine

    subroutine Fstring_step(s, dt) bind(c, name="Fstring_step")
        type(StringState), intent(inout) :: s
        real(c_double), intent(in), value :: dt
        integer :: i
        real(dp) :: w, g, wd, e, co, si, q, qd, ch, sh

        do i = 1, s%n
            w = s%omega(i)
            g = s%gamma(i)
            q = s%q(i)
            qd = s%qdot(i)

            if (w > g) then
                wd = sqrt(w*w - g*g)
                e = exp(-g * dt)
                co = cos(wd * dt)
                si = sin(wd * dt)
                s%q(i) = e * (q * co + (qd + g*q) / wd * si)
                s%qdot(i) = e * (qd * co - (g*qd + w*w*q) / wd * si)
            else if (w < g) then
                wd = sqrt(g*g - w*w)
                e = exp(-g * dt)
                ch = cosh(wd * dt)
                sh = sinh(wd * dt)
                s%q(i) = e * (q * ch + (qd + g*q) / wd * sh)
                s%qdot(i) = e * (qd * ch - (g*qd + w*w*q) / wd * sh)
            else
                e = exp(-g * dt)
                s%q(i) = e * (q + (qd + g*q) * dt)
                s%qdot(i) = e * (qd - g * (qd + g*q) * dt)
            end if
        end do
    end subroutine

    function Fstring_output(s) result(res) bind(c, name="Fstring_output")
        type(StringState), intent(in) :: s
        real(c_double) :: res
        integer :: i

        res = 0.0_c_double
        do i = 1, s%n
            res = res + s%q(i) * sin(real(i,dp) * PI * s%x_pickup / s%L)
        end do
    end function

    subroutine Fstring_mute(s, mult) bind(c, name="Fstring_mute")
        type(StringState), intent(inout) :: s
        real(c_double), intent(in), value :: mult
        integer :: i

        do i = 1, s%n
            s%gamma(i) = s%gamma(i) * mult
        end do
    end subroutine

end module string
