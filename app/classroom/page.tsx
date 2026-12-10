import { hasValidSession } from "@/lib/auth";
import AutomaticClassroomRush from "../_components/AutomaticClassroomRush";
import LoginForm from "../_components/LoginForm";
import type { Metadata } from "next";

export const metadata: Metadata = {
  title: "Automatic Classroom Rush",
};

export const dynamic = "force-dynamic";

export default async function ClassroomPage() {
  const authed = await hasValidSession();
  return <main className="container">{authed ? <AutomaticClassroomRush /> : <LoginForm />}</main>;
}
