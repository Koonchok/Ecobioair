import { hasValidSession } from "@/lib/auth";
import ClassroomDashboard from "../_components/ClassroomDashboard";
import LoginForm from "../_components/LoginForm";

export const dynamic = "force-dynamic";

export default async function ClassroomPage() {
  const authed = await hasValidSession();
  return <main className="container">{authed ? <ClassroomDashboard /> : <LoginForm />}</main>;
}
