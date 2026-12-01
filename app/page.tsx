import { hasValidSession } from "@/lib/auth";
import Dashboard from "./_components/Dashboard";
import LoginForm from "./_components/LoginForm";

export const dynamic = "force-dynamic";

export default async function Home() {
  const authed = await hasValidSession();
  return <main className="container">{authed ? <Dashboard /> : <LoginForm />}</main>;
}
