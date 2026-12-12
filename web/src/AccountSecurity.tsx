// Administrator password tools (Last (1).docx): forgot password and change password.
import React, {useState} from 'react';
import {EmailAuthProvider, reauthenticateWithCredential, sendPasswordResetEmail, updatePassword} from 'firebase/auth';
import {auth} from './firebase';

function authMessage(code: string) {
  switch (code) {
    case 'auth/invalid-credential':
    case 'auth/wrong-password': return 'Your current password is incorrect.';
    case 'auth/weak-password': return 'The new password is too weak. Use at least 8 characters.';
    case 'auth/too-many-requests': return 'Too many attempts. Wait a few minutes and try again.';
    case 'auth/requires-recent-login': return 'Please sign out, sign in again, then change your password.';
    case 'auth/network-request-failed': return 'No internet connection. Check your network and try again.';
    case 'auth/invalid-email': return 'Enter a valid email address.';
    default: return 'Something went wrong. Please try again.';
  }
}
const codeOf = (e: unknown) => (e as {code?: string})?.code ?? '';

// Shown on the sign-in screen in place of the login form.
export function ForgotPassword({onBack}: {onBack: () => void}) {
  const [busy, setBusy] = useState(false), [sent, setSent] = useState(''), [error, setError] = useState('');
  async function submit(e: React.FormEvent<HTMLFormElement>) {
    e.preventDefault(); if (!auth) return;
    const email = String(new FormData(e.currentTarget).get('email')).trim();
    setBusy(true); setError('');
    try { await sendPasswordResetEmail(auth, email); setSent(email); }
    catch (err) {
      // Do not reveal whether an account exists for this email.
      if (codeOf(err) === 'auth/user-not-found') setSent(email); else setError(authMessage(codeOf(err)));
    } finally { setBusy(false); }
  }
  return <form onSubmit={submit}>
    <p className="eyebrow">TEAM WORKSPACE</p><h2>Forgot password?</h2>
    {sent ? <><p role="status">If <strong>{sent}</strong> is an administrator account, a password reset link was sent to it. Open the email, set a new password, then sign in.</p><p className="muted">Can't find it? Check your Spam folder.</p></>
      : <><p>Enter your administrator email and we will send you a link to set a new password.</p>
        <label>Email<input required type="email" name="email" autoComplete="username"/></label>
        {error && <p role="alert" className="error">{error}</p>}
        <button className="primary" disabled={busy || !auth}>{busy ? 'Sending link…' : 'Send reset link'}</button></>}
    <button type="button" className="textbutton" onClick={onBack}>Back to sign in</button>
  </form>;
}

// Signed-in administrator changes their own password, like Facebook: current, new, retype new.
export function ChangePasswordPage() {
  const [busy, setBusy] = useState(false), [done, setDone] = useState(false), [error, setError] = useState('');
  const user = auth?.currentUser;
  async function submit(e: React.FormEvent<HTMLFormElement>) {
    e.preventDefault(); if (!user?.email) return;
    const form = e.currentTarget, data = new FormData(form);
    const current = String(data.get('current')), next = String(data.get('next')), again = String(data.get('again'));
    setError(''); setDone(false);
    if (next.length < 8) return setError('The new password must have at least 8 characters.');
    if (next !== again) return setError('The new passwords do not match.');
    if (next === current) return setError('The new password must be different from your current password.');
    setBusy(true);
    try {
      await reauthenticateWithCredential(user, EmailAuthProvider.credential(user.email, current));
      await updatePassword(user, next);
      form.reset(); setDone(true);
    } catch (err) { setError(authMessage(codeOf(err))); } finally { setBusy(false); }
  }
  return <section className="panel registration">
    <div className="panelhead"><div><h2>Change password</h2><p>Signed in as {user?.email}. Use a password you don't use on other sites.</p></div></div>
    <form className="employee-form password-form" onSubmit={submit}>
      <label className="wide">Current password<input required type="password" name="current" autoComplete="current-password"/></label>
      <label>New password<input required type="password" name="next" minLength={8} autoComplete="new-password"/></label>
      <label>Retype new password<input required type="password" name="again" minLength={8} autoComplete="new-password"/></label>
      {error && <p role="alert" className="error wide">{error}</p>}
      {done && <p role="status" className="success wide">Your password was changed. Use the new password the next time you sign in.</p>}
      <div className="wide"><button className="primary" disabled={busy}>{busy ? 'Saving…' : 'Save changes'}</button></div>
    </form>
    <div className="panelfoot"><span>Forgot your current password? Sign out, then choose "Forgot password?" on the sign-in screen.</span></div>
  </section>;
}
