module string
    use, intrinsic :: iso_c_binding, only: c_int, c_double
    use, intrinsic :: iso_fortran_env, only: dp => real64
    implicit none
    real(dp), parameter :: PI = 3.141592653589793238462643383279502884_dp
    integer, parameter :: MODES = 64

    type, bind(c) :: StringState
        real(c_double) :: L_open ! open string length (m)
        real(c_double) :: c ! wave speed (m/s)
        real(c_double) :: x0 ! pluck position from bridge (m)
        real(c_double) :: h_default ! default pluck displacement (m)
        real(c_double) :: damping ! damping coefficient
        real(c_double) :: p_exp ! damping exponent by mode
        integer(c_int) :: n ! number of active modes

        real(c_double) :: L ! current sounding length (m)
        real(c_double) :: x_pickup ! pickup/evaluation position from bridge (m)
        real(c_double) :: q(MODES) ! modal displacements
        real(c_double) :: qdot(MODES) ! modal velocities
        real(c_double) :: omega(MODES) ! modal angular frequencies (rad/s)
        real(c_double) :: gamma(MODES) ! modal damping rates (1/s)
    end type StringState

    type, bind(c) :: StringCache
        real(c_double) :: dt
        real(c_double) :: sin_xp(MODES)
        real(c_double) :: e(MODES)
        real(c_double) :: co(MODES)
        real(c_double) :: si(MODES)
        real(c_double) :: inv_wd(MODES)
        integer(c_int) :: mode_crit(MODES)
        integer(c_int) :: has_crit
        integer(c_int) :: active
        real(c_double) :: energy
    end type StringCache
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
        do i = s%n + 1, MODES
            s%q(i) = 0.0_dp
            s%qdot(i) = 0.0_dp
            s%omega(i) = 0.0_dp
            s%gamma(i) = 0.0_dp
        end do
    end subroutine

    subroutine reproject_modes(s, L_old)
        type(StringState), intent(inout) :: s
        real(dp), intent(in) :: L_old
        integer :: i, m, k, npts
        real(dp) :: L_new, L_int, dx, x, y, yd, w
        real(dp) :: qnew(MODES), qdnew(MODES)

        L_new = s%L
        if (L_old <= 0.0_dp .or. L_new <= 0.0_dp) return
        if (abs(L_new - L_old) < 1.0e-12_dp) then
            do i = 1, s%n
                s%omega(i) = real(i,dp) * PI * s%c / L_new
                s%gamma(i) = s%damping * real(i,dp)**s%p_exp
            end do
            return
        end if

        L_int = L_old
        if (L_new < L_int) L_int = L_new
        npts = 256
        dx = L_int / real(npts, dp)

        do m = 1, s%n
            qnew(m) = 0.0_dp
            qdnew(m) = 0.0_dp
        end do

        do k = 1, npts - 1
            x = real(k, dp) * dx
            y = 0.0_dp
            yd = 0.0_dp
            do i = 1, s%n
                w = sin(real(i,dp) * PI * x / L_old)
                y = y + s%q(i) * w
                yd = yd + s%qdot(i) * w
            end do
            do m = 1, s%n
                w = sin(real(m,dp) * PI * x / L_new)
                qnew(m) = qnew(m) + y * w
                qdnew(m) = qdnew(m) + yd * w
            end do
        end do

        do m = 1, s%n
            s%q(m) = (2.0_dp / L_new) * qnew(m) * dx
            s%qdot(m) = (2.0_dp / L_new) * qdnew(m) * dx
            s%omega(m) = real(m,dp) * PI * s%c / L_new
            s%gamma(m) = s%damping * real(m,dp)**s%p_exp
        end do
    end subroutine

    subroutine Fstring_play_impulse(s, fret, J) bind(c, name="Fstring_play_impulse")
        type(StringState), intent(inout) :: s
        integer(c_int), intent(in), value :: fret
        real(c_double), intent(in), value :: J

        real(dp) :: L_old, L_fretted, x_eff, ratio
        integer :: i

        if (fret < 0) then
            call Fstring_mute(s, 100.0_dp)
            return
        end if

        L_old = s%L
        L_fretted = s%L_open / (2.0_dp ** (real(fret, dp) / 12.0_dp))
        s%L = L_fretted
        call reproject_modes(s, L_old)

        ratio = s%x0 / s%L_open
        x_eff = ratio * s%L
        if (x_eff >= s%L * 0.95_dp) x_eff = s%L * 0.95_dp
        if (x_eff <= 0.0_dp) x_eff = s%L * 0.5_dp

        do i = 1, s%n
            s%qdot(i) = s%qdot(i) + &
                (2.0_dp * J / s%L) * sin(real(i,dp) * PI * x_eff / s%L)
        end do
    end subroutine

    subroutine Fstring_play_fret(s, fret, vel) bind(c, name="Fstring_play_fret")
        type(StringState), intent(inout) :: s
        integer(c_int), intent(in), value :: fret
        real(c_double), intent(in), value :: vel

        real(dp) :: L_fretted, x0_eff, h_eff, ratio

        if (fret < 0) then
            call Fstring_mute(s, 100.0_dp)
            return
        end if

        L_fretted = s%L_open / (2.0_dp ** (real(fret, dp) / 12.0_dp))
        ratio = s%x0 / s%L_open
        x0_eff = ratio * L_fretted
        if (x0_eff >= L_fretted * 0.95_dp) x0_eff = L_fretted * 0.95_dp
        if (x0_eff <= 0.0_dp) x0_eff = L_fretted * 0.5_dp

        s%L = L_fretted
        h_eff = s%h_default * vel

        call Fstring_pluck(s, s%c, x0_eff, h_eff, s%damping, s%p_exp)
    end subroutine

    subroutine Fstring_cache_update(s, sc) bind(c, name="Fstring_cache_update")
        type(StringState), intent(in) :: s
        type(StringCache), intent(inout) :: sc
        integer :: i
        real(dp) :: w, g, wd, dtv, en

        dtv = sc%dt
        sc%has_crit = 0
        en = 0.0_dp
        do i = 1, s%n
            sc%sin_xp(i) = sin(real(i,dp) * PI * s%x_pickup / s%L)
            w = s%omega(i)
            g = s%gamma(i)
            sc%e(i) = exp(-g * dtv)
            if (w > g) then
                wd = sqrt(w*w - g*g)
                sc%co(i) = cos(wd * dtv)
                sc%si(i) = sin(wd * dtv)
                sc%inv_wd(i) = 1.0_dp / wd
                sc%mode_crit(i) = 0
            else if (w < g) then
                wd = sqrt(g*g - w*w)
                sc%co(i) = cosh(wd * dtv)
                sc%si(i) = sinh(wd * dtv)
                sc%inv_wd(i) = 1.0_dp / wd
                sc%mode_crit(i) = 0
            else
                sc%co(i) = 1.0_dp
                sc%si(i) = 0.0_dp
                sc%inv_wd(i) = 0.0_dp
                sc%mode_crit(i) = 1
                sc%has_crit = 1
            end if
            en = en + s%q(i) * s%q(i)
        end do
        do i = s%n + 1, MODES
            sc%sin_xp(i) = 0.0_dp
            sc%e(i) = 0.0_dp
            sc%co(i) = 0.0_dp
            sc%si(i) = 0.0_dp
            sc%inv_wd(i) = 0.0_dp
            sc%mode_crit(i) = 0
        end do
        sc%energy = en
        sc%active = 1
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

    subroutine Fstring_step_fast(s, sc) bind(c, name="Fstring_step_fast")
        type(StringState), intent(inout) :: s
        type(StringCache), intent(inout) :: sc
        integer :: i
        real(dp) :: w, g, q, qd, e, co, si, invwd, en, qn, qdn, dtv

        dtv = sc%dt
        en = 0.0_dp
        if (sc%has_crit == 0) then
            do i = 1, s%n
                w = s%omega(i)
                g = s%gamma(i)
                q = s%q(i)
                qd = s%qdot(i)
                e = sc%e(i)
                co = sc%co(i)
                si = sc%si(i)
                invwd = sc%inv_wd(i)
                qn = e * (q * co + (qd + g*q) * invwd * si)
                qdn = e * (qd * co - (g*qd + w*w*q) * invwd * si)
                s%q(i) = qn
                s%qdot(i) = qdn
                en = en + qn * qn
            end do
        else
            do i = 1, s%n
                w = s%omega(i)
                g = s%gamma(i)
                q = s%q(i)
                qd = s%qdot(i)
                e = sc%e(i)
                if (sc%mode_crit(i) == 0) then
                    co = sc%co(i)
                    si = sc%si(i)
                    invwd = sc%inv_wd(i)
                    qn = e * (q * co + (qd + g*q) * invwd * si)
                    qdn = e * (qd * co - (g*qd + w*w*q) * invwd * si)
                else
                    qn = e * (q + (qd + g*q) * dtv)
                    qdn = e * (qd - g * (qd + g*q) * dtv)
                end if
                s%q(i) = qn
                s%qdot(i) = qdn
                en = en + qn * qn
            end do
        end if
        sc%energy = en
        if (en < 1.0e-20_dp) sc%active = 0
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

    function Fstring_output_fast(s, sc) result(res) bind(c, name="Fstring_output_fast")
        type(StringState), intent(in) :: s
        type(StringCache), intent(in) :: sc
        real(c_double) :: res
        integer :: i

        res = 0.0_c_double
        do i = 1, s%n
            res = res + s%q(i) * sc%sin_xp(i)
        end do
    end function

    subroutine Fstring_mute(s, mult) bind(c, name="Fstring_mute")
        type(StringState), intent(inout) :: s
        real(c_double), intent(in), value :: mult
        integer :: i

        do i = 1, s%n
            s%gamma(i) = s%damping * real(i,dp)**s%p_exp * mult
        end do
    end subroutine

end module string
